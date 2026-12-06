#include "guard.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>
#include <cmath>

namespace {
int readInt(const QString &path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed().toInt() : 0;
}

QStringList cpufreqDirs(const QString &root) {
    // cpu0, cpu1, … in numeric order; offline cores have no cpufreq directory.
    QDir dir(root + "/sys/devices/system/cpu");
    QStringList cores = dir.entryList({"cpu[0-9]*"}, QDir::Dirs);
    std::sort(cores.begin(), cores.end(), [](const QString &a, const QString &b) { return a.mid(3).toInt() < b.mid(3).toInt(); });
    QStringList result;
    for (const QString &c : cores) {
        const QString path = dir.filePath(c + "/cpufreq");
        if (QFileInfo::exists(path + "/scaling_max_freq"))
            result << path;
    }
    return result;
}
}

GuardConfig GuardConfig::read(const QString &file) {
    GuardConfig c;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return c;
    for (const QString &line : QString::fromUtf8(f.readAll()).split('\n')) {
        const QString key = line.section('=', 0, 0).trimmed(), value = line.section('=', 1).trimmed();
        if (key == "enabled")
            c.enabled = value == "1" || value == "true";
        else if (key == "limit")
            c.limit = std::clamp(value.toInt(), minLimit, maxLimit);
    }
    return c;
}

bool GuardConfig::write(const QString &file) const {
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QString("# pulso temperature guard\nenabled=%1\nlimit=%2\n")
                .arg(enabled ? 1 : 0).arg(std::clamp(limit, minLimit, maxLimit)).toUtf8());
    if (!f.commit())
        return false;
    QFile::setPermissions(file, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
    return true;
}

GuardStatus GuardStatus::read(const QString &file, qint64 maxAgeMs) {
    GuardStatus s;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return s;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    // The service rewrites the file every second; an old one means it stopped.
    s.running = QDateTime::currentMSecsSinceEpoch() - qint64(o.value("time").toDouble()) < maxAgeMs;
    s.enabled = o.value("enabled").toBool();
    s.limit = o.value("limit").toInt(85);
    s.capPercent = o.value("capPercent").toInt(100);
    s.throttling = o.value("throttling").toBool();
    s.temp = o.value("temp").toDouble(-1);
    return s;
}

bool Guard::supported(const QString &root) {
    return !cpufreqDirs(root.endsWith('/') ? root.chopped(1) : root).isEmpty();
}

Guard::Guard(const QString &root, const QString &configFile, const QString &statusFile, const QString &baselineFile)
    : m_configFile(configFile), m_statusFile(statusFile), m_baselineFile(baselineFile) {
    writeFile = [](const QString &file, int khz) {
        QFile f(file);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(QByteArray::number(khz));
    };
    const QString r = root.endsWith('/') ? root.chopped(1) : root;
    for (const QString &dir : cpufreqDirs(r)) {
        Core c;
        c.file = dir + "/scaling_max_freq";
        c.max = readInt(dir + "/cpuinfo_max_freq");
        c.min = readInt(dir + "/cpuinfo_min_freq");
        c.baseline = readInt(c.file);
        if (c.max <= 0)
            continue;
        if (c.baseline <= 0 || c.baseline > c.max)
            c.baseline = c.max;
        m_cores << c;
    }

    // A baseline file left behind means the guard stopped while holding the
    // CPU back (a crash or a power cut), so the ceilings in sysfs are the
    // guard's own; the saved ones are the real ones.
    QFile saved(m_baselineFile);
    if (saved.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> values = saved.readAll().trimmed().split(' ');
        if (values.size() == m_cores.size())
            for (int i = 0; i < m_cores.size(); ++i)
                if (const int v = values[i].toInt(); v > 0 && v <= m_cores[i].max)
                    m_cores[i].baseline = v;
        saved.close();
        // Undo what the previous run left behind before deciding anything.
        apply(true);
        QFile::remove(m_baselineFile);
    }

    for (const Core &c : m_cores)
        m_floor = std::max(m_floor, int(std::ceil(100.0 * c.min / c.baseline)));
    m_floor = std::clamp(m_floor, 1, 100);
}

QList<int> Guard::baseline() const {
    QList<int> list;
    for (const Core &c : m_cores)
        list << c.baseline;
    return list;
}

int Guard::nextCap(int cap, double temp, int limit, int floor) {
    if (temp > limit) {
        // The further over, the bigger the cut: 5 points per degree, at
        // least 5, at most 25 in one second.
        cap -= int(std::clamp(5.0 * (temp - limit), 5.0, 25.0));
    } else if (temp < limit - 4) {
        cap += 3;
    }
    return std::clamp(cap, floor, 100);
}

// At full speed, follow whatever ceiling the system has set (TLP and
// auto-cpufreq change it on AC/battery switches), so restoring never undoes
// their choice.
void Guard::adoptBaseline() {
    for (Core &c : m_cores) {
        const int now = readInt(c.file);
        if (now > 0 && now <= c.max)
            c.baseline = now;
    }
}

void Guard::saveBaseline() const {
    QStringList values;
    for (const Core &c : m_cores)
        values << QString::number(c.baseline);
    QDir().mkpath(QFileInfo(m_baselineFile).absolutePath());
    QSaveFile f(m_baselineFile);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(values.join(' ').toUtf8());
        f.commit();
    }
}

int Guard::writeCeiling(Core &c, int target) {
    int khz = target;
    for (int attempt = 0; attempt < 40; ++attempt) {
        if (c.snapsFrom && khz >= c.snapsFrom && khz < c.baseline)
            khz = std::max(c.min, c.snapsFrom - 100000);
        writeFile(c.file, khz);
        const int held = readInt(c.file);
        if (held <= khz || khz <= c.min || khz >= c.baseline)
            return held;
        c.snapsFrom = c.snapsFrom ? std::min(c.snapsFrom, khz) : khz;
    }
    return readInt(c.file);
}

void Guard::apply(bool force) {
    for (Core &c : m_cores) {
        int target = m_cap >= 100 ? c.baseline : std::max(c.min, int(qint64(c.baseline) * m_cap / 100));
        if (m_cap < 100 && c.snapsFrom && target >= c.snapsFrom)
            target = std::max(c.min, c.snapsFrom - 100000);
        const int now = readInt(c.file);
        bool write = force;
        if (m_cap >= 100)
            write = write || (c.written && now == c.written);
        else
            write = write || now > target || (c.written && now == c.written && now != target);
        if (!write || now == target) {
            if (m_cap >= 100)
                c.written = 0;
            continue;
        }
        const int held = writeCeiling(c, target);
        c.written = m_cap >= 100 ? 0 : held;
    }
}

void Guard::restore() {
    if (m_cap < 100) {
        m_cap = 100;
        apply();
    }
    QFile::remove(m_baselineFile);
}

int Guard::step(double temp) {
    const GuardConfig config = GuardConfig::read(m_configFile);
    if (m_cap >= 100 && !QFileInfo::exists(m_baselineFile))
        adoptBaseline();
    int next = 100;
    if (config.enabled && temp > 0)
        next = nextCap(m_cap, temp, config.limit, m_floor);
    if (next != m_cap && m_cap >= 100)
        saveBaseline();
    const bool changed = next != m_cap;
    m_cap = next;
    // Every second while limiting, in case another tool raised the ceiling.
    if (changed || m_cap < 100)
        apply();
    if (changed && m_cap >= 100)
        QFile::remove(m_baselineFile);
    writeStatus(config, temp);
    return m_cap;
}

void Guard::writeStatus(const GuardConfig &config, double temp) {
    QDir().mkpath(QFileInfo(m_statusFile).absolutePath());
    QSaveFile f(m_statusFile);
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(QJsonDocument(QJsonObject{
        {"time", double(QDateTime::currentMSecsSinceEpoch())},
        {"enabled", config.enabled},
        {"limit", config.limit},
        {"capPercent", m_cap},
        {"throttling", m_cap < 100},
        {"temp", temp},
    }).toJson(QJsonDocument::Compact));
    if (f.commit())
        QFile::setPermissions(m_statusFile, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
}
