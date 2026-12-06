#include "monitor.h"

#include <QCoreApplication>
#include <QLocale>
#include <QStandardPaths>
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cmath>
#include <cstring>

Monitor::Monitor(Sampler *sampler, bool demo, const QString &guardStatusFile, const QString &guardConfigFile,
                 QObject *parent)
    : QObject(parent), m_sampler(sampler), m_demo(demo), m_guardSupported(demo || Guard::supported()),
      m_guardStatusFile(guardStatusFile), m_guardConfigFile(guardConfigFile) {
    for (auto *h : {&m_cpuHistory, &m_memHistory, &m_tempHistory, &m_rxHistory, &m_txHistory})
        for (int i = 0; i < historyLength; ++i)
            h->append(0.0);

    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &Monitor::refresh);
    m_timer.start();

    connect(&m_guardProcess, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        // pkexec exits 126 when the user dismisses the password prompt and
        // 127 when they aren't authorized.
        if (status != QProcess::NormalExit)
            m_guardError = tr("The settings helper crashed");
        else if (code == 126 || code == 127)
            m_guardError = tr("Not authorized to change the limit");
        else if (code != 0)
            m_guardError = tr("Could not change the limit: %1").arg(QString::fromUtf8(m_guardProcess.readAllStandardError()).trimmed());
        else
            m_guardError.clear();
        readGuard();
        emit guardChanged();
    });
    connect(&m_guardProcess, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        m_guardError = tr("pkexec is not installed");
        emit guardChanged();
    });

    // A first reading primes the counters; the second, a moment later, gives
    // the window real rates instead of a second of zeros.
    if (m_demo) {
        // Fill the charts so a screenshot shows a full minute.
        for (int i = 0; i < historyLength; ++i)
            refresh();
        return;
    }
    m_sampler->sample();
    QTimer::singleShot(250, this, &Monitor::refresh);
}

QVariantList Monitor::cores() const {
    QVariantList list;
    for (double c : m_s.cores)
        list << c;
    return list;
}

QVariantList Monitor::sensors() const {
    QVariantList list;
    for (const Sensor &s : m_s.sensors)
        list << QVariantMap{{"label", s.label}, {"celsius", s.celsius}};
    return list;
}

QVariantList Monitor::fans() const {
    QVariantList list;
    for (const Fan &f : m_s.fans)
        list << QVariantMap{{"label", f.label}, {"rpm", f.rpm}, {"max", f.max}};
    return list;
}

QString Monitor::load() const {
    const QLocale l;
    return l.toString(m_s.load1, 'f', 2) + "  " + l.toString(m_s.load5, 'f', 2) + "  " + l.toString(m_s.load15, 'f', 2);
}

QVariantList Monitor::top(QList<ProcessInfo> processes, bool byCpu, int count) {
    // The same program often runs as many processes (browsers, Electron), so
    // they are grouped by name: what matters is what each program costs.
    QHash<QString, ProcessInfo> grouped;
    QHash<QString, int> instances;
    for (const ProcessInfo &p : processes) {
        auto &g = grouped[p.name];
        if (g.name.isEmpty()) {
            g.name = p.name;
            g.pid = p.pid;
        }
        g.cpu += p.cpu;
        g.rss += p.rss;
        ++instances[p.name];
    }
    QList<ProcessInfo> list = grouped.values();
    std::sort(list.begin(), list.end(), [byCpu](const ProcessInfo &a, const ProcessInfo &b) {
        return byCpu ? (a.cpu != b.cpu ? a.cpu > b.cpu : a.rss > b.rss) : a.rss > b.rss;
    });
    QVariantList result;
    for (int i = 0; i < std::min<qsizetype>(count, list.size()); ++i)
        result << QVariantMap{{"name", list[i].name}, {"pid", list[i].pid}, {"cpu", list[i].cpu},
                              {"rss", double(list[i].rss)}, {"count", instances.value(list[i].name)}};
    return result;
}

Snapshot Monitor::demoSnapshot(int tick) {
    Snapshot s;
    const double t = tick / 6.0;
    s.cpu = 34 + 18 * std::sin(t) + 6 * std::sin(t * 3.1);
    for (int i = 0; i < 8; ++i)
        s.cores << std::clamp(s.cpu + 25 * std::sin(t + i * 1.7), 2.0, 100.0);
    s.temp = 58 + 9 * std::sin(t * 0.7) + s.cpu / 10;
    s.sensors = {{"Package id 0", s.temp}, {"Core 0", s.temp - 3}, {"Core 4", s.temp - 1}, {"Core 8", s.temp - 6}};
    s.fans = {{"CPU", int(2400 + 20 * s.temp), 6000}};
    s.memTotal = 16ull << 30;
    s.memUsed = uint64_t((7.2 + 0.4 * std::sin(t * 0.3)) * (1ull << 30));
    s.swapTotal = 8ull << 30;
    s.swapUsed = 120ull << 20;
    s.rxRate = 1.8e6 * (1.1 + std::sin(t * 1.3)) + 2e4;
    s.txRate = 2.4e5 * (1.1 + std::sin(t * 0.9 + 1));
    s.rxTotal = 4ull << 30;
    s.txTotal = 610ull << 20;
    s.load1 = 2.14; s.load5 = 1.87; s.load15 = 1.52;
    s.uptime = 3 * 3600 + 25 * 60;
    s.processCount = 214;
    const struct { const char *name; double cpu; double mb; int copies; } apps[] = {
        {"chromium", 22, 1450, 9}, {"code", 11, 820, 5}, {"Hyprland", 6.5, 180, 1}, {"quickshell", 2.1, 310, 1},
        {"alacritty", 1.4, 95, 2}, {"spotify", 1.2, 410, 3}, {"pipewire", 0.8, 32, 1}, {"Xwayland", 0.4, 60, 1},
        {"node", 3.4, 520, 2}, {"signal-desktop", 0.6, 380, 4},
    };
    int pid = 1200;
    for (const auto &a : apps)
        for (int i = 0; i < a.copies; ++i)
            s.processes << ProcessInfo{pid++, a.name, a.cpu * (1 + 0.3 * std::sin(t + pid)) / a.copies,
                                       uint64_t(a.mb * 1048576 / a.copies)};
    return s;
}

void Monitor::refresh() {
    m_s = m_demo ? demoSnapshot(m_tick++) : m_sampler->sample();
    m_topCpu = top(m_s.processes, true, 8);
    m_topMem = top(m_s.processes, false, 8);
    m_s.processes.clear();

    auto push = [](QVariantList &h, double v) {
        h.removeFirst();
        h.append(v);
    };
    push(m_cpuHistory, m_s.cpu);
    push(m_memHistory, m_s.memTotal ? 100.0 * m_s.memUsed / m_s.memTotal : 0);
    push(m_tempHistory, std::max(0.0, m_s.temp));
    push(m_rxHistory, m_s.rxRate);
    push(m_txHistory, m_s.txRate);
    emit changed();
    readGuard();
}

void Monitor::readGuard() {
    GuardStatus next = GuardStatus::read(m_guardStatusFile);
    if (m_demo) {
        next.running = next.enabled = true;
        next.limit = 80;
        next.capPercent = 100;
        next.throttling = false;
    } else if (!next.running) {
        // The service only runs while the limit is on; otherwise the
        // config file tells what the switch should show.
        const GuardConfig config = GuardConfig::read(m_guardConfigFile);
        next.enabled = config.enabled;
        next.limit = config.limit;
        next.capPercent = 100;
        next.throttling = false;
    }
    const bool same = next.running == m_guard.running && next.enabled == m_guard.enabled &&
                      next.limit == m_guard.limit && next.capPercent == m_guard.capPercent &&
                      next.throttling == m_guard.throttling;
    m_guard = next;
    if (!same)
        emit guardChanged();
}

void Monitor::setGuard(bool enabled, int limit) {
    if (guardBusy())
        return;
    const QString pkexec = QStandardPaths::findExecutable("pkexec");
    if (pkexec.isEmpty()) {
        m_guardError = tr("pkexec is not installed");
        emit guardChanged();
        return;
    }
    // Polkit matches the action by the installed binary's path, so call
    // /usr/bin/pulso even when running a development build.
    m_guardProcess.start(pkexec, {"/usr/bin/pulso", "guard-set", enabled ? "on" : "off",
                                  QString::number(std::clamp(limit, GuardConfig::minLimit, GuardConfig::maxLimit))});
    emit guardChanged();
}

QString Monitor::terminate(int pid) {
    if (pid <= 1)
        return tr("Refusing to stop process %1").arg(pid);
    if (::kill(pid, SIGTERM) == 0)
        return {};
    if (errno == EPERM)
        return tr("That process belongs to another user");
    return QString::fromLocal8Bit(std::strerror(errno));
}
