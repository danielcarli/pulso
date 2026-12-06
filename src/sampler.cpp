#include "sampler.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <algorithm>
#include <unistd.h>

Sampler::Sampler(const QString &root) : m_root(root.endsWith('/') ? root.chopped(1) : root) {
    const long page = sysconf(_SC_PAGESIZE);
    if (page > 0)
        m_pageSize = page;
}

QByteArray Sampler::read(const QString &relative) const {
    QFile file(path(relative));
    // /proc files report a size of zero, so read until the end instead of
    // trusting size().
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return file.readAll();
}

QString Sampler::formatBytes(double bytes) {
    static const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    int unit = 0;
    while (bytes >= 1024 && unit < 4) {
        bytes /= 1024;
        ++unit;
    }
    return QString::number(bytes, 'f', bytes < 10 && unit > 0 ? 1 : 0) + " " + units[unit];
}

Snapshot Sampler::sample(bool withProcesses) {
    Snapshot s;
    const int64_t now = QDateTime::currentMSecsSinceEpoch();
    const double seconds = m_prevMs ? (now - m_prevMs) / 1000.0 : 0;
    m_prevMs = now;

    readCpu(s);
    readMemory(s);
    readNetwork(s, seconds);
    readSensors(s);
    readLoad(s);
    if (withProcesses)
        readProcesses(s, m_lastTotalDelta);
    return s;
}

void Sampler::readCpu(Snapshot &s) {
    const QList<QByteArray> lines = read("/proc/stat").split('\n');
    QList<uint64_t> totals, idles;
    for (const QByteArray &line : lines) {
        if (!line.startsWith("cpu"))
            continue;
        const QList<QByteArray> f = line.simplified().split(' ');
        if (f.size() < 5)
            continue;
        uint64_t total = 0;
        // guest and guest_nice are already counted in user and nice.
        for (int i = 1; i < f.size() && i <= 8; ++i)
            total += f[i].toULongLong();
        totals << total;
        idles << f[4].toULongLong() + (f.size() > 5 ? f[5].toULongLong() : 0);   // idle + iowait
    }
    if (totals.isEmpty())
        return;
    m_coreCount = std::max<qsizetype>(1, totals.size() - 1);

    auto percent = [&](int i) {
        if (i >= m_prevTotal.size())
            return 0.0;
        const double dt = double(totals[i] - m_prevTotal[i]);
        const double di = double(idles[i] - m_prevIdle[i]);
        return dt > 0 ? std::clamp(100.0 * (dt - di) / dt, 0.0, 100.0) : 0.0;
    };
    s.cpu = percent(0);
    for (int i = 1; i < totals.size(); ++i)
        s.cores << percent(i);
    m_lastTotalDelta = m_prevTotal.isEmpty() ? 0 : totals[0] - m_prevTotal[0];
    m_prevTotal = totals;
    m_prevIdle = idles;
}

void Sampler::readMemory(Snapshot &s) {
    QHash<QByteArray, uint64_t> kb;
    for (const QByteArray &line : read("/proc/meminfo").split('\n')) {
        const int colon = line.indexOf(':');
        if (colon > 0)
            kb.insert(line.left(colon), line.mid(colon + 1).trimmed().split(' ').value(0).toULongLong());
    }
    s.memTotal = kb.value("MemTotal") * 1024;
    // MemAvailable is the kernel's own estimate of what programs could still
    // get, so "used" matches what free(1) and btop report.
    const uint64_t available = kb.value("MemAvailable", kb.value("MemFree")) * 1024;
    s.memUsed = s.memTotal > available ? s.memTotal - available : 0;
    s.memCache = (kb.value("Cached") + kb.value("Buffers")) * 1024;
    s.swapTotal = kb.value("SwapTotal") * 1024;
    const uint64_t swapFree = kb.value("SwapFree") * 1024;
    s.swapUsed = s.swapTotal > swapFree ? s.swapTotal - swapFree : 0;
}

void Sampler::readNetwork(Snapshot &s, double seconds) {
    uint64_t rx = 0, tx = 0;
    const QList<QByteArray> lines = read("/proc/net/dev").split('\n');
    for (const QByteArray &line : lines) {
        const int colon = line.indexOf(':');
        if (colon < 0)
            continue;
        const QByteArray name = line.left(colon).trimmed();
        // Loopback, container bridges and VPN tunnels carry bytes that also
        // cross a physical link, so counting them would count traffic twice.
        static const char *virtualPrefixes[] = {"veth", "docker", "br-", "virbr", "vnet", "tun", "tap",
                                                "wg", "tailscale", "zt", "nordlynx", "proton", "cni", "flannel"};
        bool skip = name == "lo";
        for (const char *prefix : virtualPrefixes)
            skip = skip || name.startsWith(prefix);
        if (skip)
            continue;
        const QList<QByteArray> f = line.mid(colon + 1).simplified().split(' ');
        if (f.size() < 9)
            continue;
        rx += f[0].toULongLong();
        tx += f[8].toULongLong();
    }
    s.rxTotal = rx;
    s.txTotal = tx;
    // A counter that went backwards means an interface went away; skip that
    // reading rather than report a huge spike.
    if (seconds > 0 && rx >= m_prevRx && tx >= m_prevTx && (m_prevRx || m_prevTx)) {
        s.rxRate = (rx - m_prevRx) / seconds;
        s.txRate = (tx - m_prevTx) / seconds;
    }
    m_prevRx = rx;
    m_prevTx = tx;
}

void Sampler::readSensors(Snapshot &s) {
    // CPU drivers first: their readings decide the headline temperature.
    static const QStringList cpuDrivers{"coretemp", "k10temp", "zenpower", "cpu_thermal", "soc_thermal"};
    const QDir hwmon(path("/sys/class/hwmon"));
    const QStringList entries = hwmon.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    double hottestCpu = -1;
    double hottestAny = -1;
    for (const QString &entry : entries) {
        const QString base = "/sys/class/hwmon/" + entry + "/";
        const QString driver = QString::fromUtf8(read(base + "name")).trimmed();
        const bool cpu = cpuDrivers.contains(driver);
        const QStringList files = QDir(path(base)).entryList({"temp*_input", "fan*_input"}, QDir::Files, QDir::Name);
        for (const QString &file : files) {
            const QString stem = file.chopped(6);   // drop "_input"
            const QByteArray raw = read(base + file).trimmed();
            bool ok = false;
            const double value = raw.toDouble(&ok);
            if (!ok)
                continue;
            QString label = QString::fromUtf8(read(base + stem + "_label")).trimmed();
            if (stem.startsWith("fan")) {
                s.fans << Fan{label.isEmpty() ? driver + " " + stem : label, int(value),
                              read(base + stem + "_max").trimmed().toInt()};
                continue;
            }
            const double celsius = value / 1000.0;
            // Disconnected probes read 0 or absurd values; the battery and
            // the charger aren't the computer's temperature.
            if (celsius <= 0 || celsius > 150 || driver == "BAT0" || driver.startsWith("ADP"))
                continue;
            if (cpu) {
                s.sensors << Sensor{label.isEmpty() ? driver : label, celsius};
                hottestCpu = std::max(hottestCpu, celsius);
            }
            hottestAny = std::max(hottestAny, celsius);
        }
    }
    if (hottestCpu < 0) {
        // No CPU driver loaded: fall back to the ACPI thermal zones.
        const QStringList zones = QDir(path("/sys/class/thermal")).entryList({"thermal_zone*"}, QDir::Dirs, QDir::Name);
        for (const QString &zone : zones) {
            const double celsius = read("/sys/class/thermal/" + zone + "/temp").trimmed().toDouble() / 1000.0;
            if (celsius <= 0 || celsius > 150)
                continue;
            s.sensors << Sensor{QString::fromUtf8(read("/sys/class/thermal/" + zone + "/type")).trimmed(), celsius};
            hottestCpu = std::max(hottestCpu, celsius);
        }
    }
    s.temp = hottestCpu >= 0 ? hottestCpu : hottestAny;
}

void Sampler::readLoad(Snapshot &s) {
    const QList<QByteArray> f = read("/proc/loadavg").split(' ');
    if (f.size() >= 3) {
        s.load1 = f[0].toDouble();
        s.load5 = f[1].toDouble();
        s.load15 = f[2].toDouble();
    }
    s.uptime = read("/proc/uptime").split(' ').value(0).toDouble();
}

void Sampler::readProcesses(Snapshot &s, uint64_t totalDelta) {
    QHash<int, uint64_t> ticks;
    const QStringList entries = QDir(path("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    // The aggregate line counts every core, so a busy single thread shows as
    // 100% of one core, the way top and btop show it.
    const double perCore = totalDelta ? double(totalDelta) / m_coreCount : 0;
    for (const QString &entry : entries) {
        bool numeric = false;
        const int pid = entry.toInt(&numeric);
        if (!numeric)
            continue;
        const QByteArray stat = read("/proc/" + entry + "/stat");
        // The name sits in parentheses and may itself contain spaces or
        // parentheses, so split after the last ')'.
        const int open = stat.indexOf('('), close = stat.lastIndexOf(')');
        if (open < 0 || close < open)
            continue;
        const QList<QByteArray> f = stat.mid(close + 2).split(' ');
        if (f.size() < 22)
            continue;
        const uint64_t t = f[11].toULongLong() + f[12].toULongLong();   // utime + stime
        ticks.insert(pid, t);
        ++s.processCount;

        ProcessInfo p;
        p.pid = pid;
        p.name = QString::fromUtf8(stat.mid(open + 1, close - open - 1));
        p.rss = f[21].toULongLong() * uint64_t(m_pageSize);
        const auto prev = m_prevTicks.constFind(pid);
        if (perCore > 0 && prev != m_prevTicks.constEnd() && t >= *prev)
            p.cpu = 100.0 * double(t - *prev) / perCore;
        if (p.rss > 0 || p.cpu > 0)    // kernel threads have neither
            s.processes << p;
    }
    m_prevTicks = ticks;
}
