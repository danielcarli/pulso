#pragma once

#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantList>

#include "guard.h"
#include "sampler.h"

// The window's view of the machine: one reading a second, the last minute of
// history for the charts, the top processes, and the temperature guard.
// Everything changes together, so QML listens to one `changed` signal.
class Monitor : public QObject {
    Q_OBJECT
    Q_PROPERTY(double cpu READ cpu NOTIFY changed)
    Q_PROPERTY(QVariantList cores READ cores NOTIFY changed)
    Q_PROPERTY(double temp READ temp NOTIFY changed)
    Q_PROPERTY(QVariantList sensors READ sensors NOTIFY changed)
    Q_PROPERTY(QVariantList fans READ fans NOTIFY changed)
    Q_PROPERTY(double memUsed READ memUsed NOTIFY changed)
    Q_PROPERTY(double memTotal READ memTotal NOTIFY changed)
    Q_PROPERTY(double memCache READ memCache NOTIFY changed)
    Q_PROPERTY(double swapUsed READ swapUsed NOTIFY changed)
    Q_PROPERTY(double swapTotal READ swapTotal NOTIFY changed)
    Q_PROPERTY(double rxRate READ rxRate NOTIFY changed)
    Q_PROPERTY(double txRate READ txRate NOTIFY changed)
    Q_PROPERTY(double rxTotal READ rxTotal NOTIFY changed)
    Q_PROPERTY(double txTotal READ txTotal NOTIFY changed)
    Q_PROPERTY(QVariantList topCpu READ topCpu NOTIFY changed)
    Q_PROPERTY(QVariantList topMem READ topMem NOTIFY changed)
    Q_PROPERTY(QVariantList cpuHistory READ cpuHistory NOTIFY changed)
    Q_PROPERTY(QVariantList memHistory READ memHistory NOTIFY changed)
    Q_PROPERTY(QVariantList tempHistory READ tempHistory NOTIFY changed)
    Q_PROPERTY(QVariantList rxHistory READ rxHistory NOTIFY changed)
    Q_PROPERTY(QVariantList txHistory READ txHistory NOTIFY changed)
    Q_PROPERTY(QString load READ load NOTIFY changed)
    Q_PROPERTY(double uptime READ uptime NOTIFY changed)
    Q_PROPERTY(int processCount READ processCount NOTIFY changed)

    Q_PROPERTY(bool guardSupported READ guardSupported CONSTANT)
    Q_PROPERTY(bool guardRunning READ guardRunning NOTIFY guardChanged)
    Q_PROPERTY(bool guardEnabled READ guardEnabled NOTIFY guardChanged)
    Q_PROPERTY(int guardLimit READ guardLimit NOTIFY guardChanged)
    Q_PROPERTY(int guardCap READ guardCap NOTIFY guardChanged)
    Q_PROPERTY(bool guardThrottling READ guardThrottling NOTIFY guardChanged)
    Q_PROPERTY(bool guardBusy READ guardBusy NOTIFY guardChanged)
    Q_PROPERTY(QString guardError READ guardError NOTIFY guardChanged)

public:
    explicit Monitor(Sampler *sampler, bool demo = false, const QString &guardStatusFile = "/run/pulso/guard.json",
                     const QString &guardConfigFile = "/etc/pulso/guard.conf", QObject *parent = nullptr);

    static constexpr int historyLength = 60;

    double cpu() const { return m_s.cpu; }
    QVariantList cores() const;
    double temp() const { return m_s.temp; }
    QVariantList sensors() const;
    QVariantList fans() const;
    double memUsed() const { return double(m_s.memUsed); }
    double memTotal() const { return double(m_s.memTotal); }
    double memCache() const { return double(m_s.memCache); }
    double swapUsed() const { return double(m_s.swapUsed); }
    double swapTotal() const { return double(m_s.swapTotal); }
    double rxRate() const { return m_s.rxRate; }
    double txRate() const { return m_s.txRate; }
    double rxTotal() const { return double(m_s.rxTotal); }
    double txTotal() const { return double(m_s.txTotal); }
    QVariantList topCpu() const { return m_topCpu; }
    QVariantList topMem() const { return m_topMem; }
    QVariantList cpuHistory() const { return m_cpuHistory; }
    QVariantList memHistory() const { return m_memHistory; }
    QVariantList tempHistory() const { return m_tempHistory; }
    QVariantList rxHistory() const { return m_rxHistory; }
    QVariantList txHistory() const { return m_txHistory; }
    QString load() const;
    double uptime() const { return m_s.uptime; }
    int processCount() const { return m_s.processCount; }

    bool guardSupported() const { return m_guardSupported; }
    bool guardRunning() const { return m_guard.running; }
    bool guardEnabled() const { return m_guard.enabled; }
    int guardLimit() const { return m_guard.limit; }
    int guardCap() const { return m_guard.capPercent; }
    bool guardThrottling() const { return m_guard.throttling; }
    bool guardBusy() const { return m_guardProcess.state() != QProcess::NotRunning; }
    QString guardError() const { return m_guardError; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QString bytes(double value) const { return Sampler::formatBytes(value); }
    // Asks the system (through polkit) to change the guard's settings.
    Q_INVOKABLE void setGuard(bool enabled, int limit);
    // SIGTERM, so the program can save and exit cleanly. Only works on the
    // user's own processes; anything else reports why.
    Q_INVOKABLE QString terminate(int pid);

    static QVariantList top(QList<ProcessInfo> processes, bool byCpu, int count);
    // Made-up but plausible readings, for screenshots without anyone's data.
    static Snapshot demoSnapshot(int tick);

signals:
    void changed();
    void guardChanged();

private:
    void readGuard();

    Sampler *m_sampler;
    bool m_demo = false;
    int m_tick = 0;
    bool m_guardSupported = true;
    QString m_guardStatusFile, m_guardConfigFile;
    Snapshot m_s;
    QTimer m_timer;
    QVariantList m_topCpu, m_topMem;
    QVariantList m_cpuHistory, m_memHistory, m_tempHistory, m_rxHistory, m_txHistory;
    GuardStatus m_guard;
    QProcess m_guardProcess;
    QString m_guardError;
};
