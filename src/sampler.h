#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <cstdint>

// Reads the kernel's own counters (/proc and /sys) and turns two consecutive
// readings into rates. No GUI and no external tools, so the bar stream and
// the window share it and the tests can point it at a fake root.
struct ProcessInfo {
    int pid = 0;
    QString name;
    double cpu = 0;        // percent of one core, like top
    uint64_t rss = 0;      // bytes
};

struct Sensor {
    QString label;
    double celsius = 0;
};

struct Fan {
    QString label;
    int rpm = 0;
    int max = 0;
};

struct Snapshot {
    double cpu = 0;                 // percent of all cores
    QList<double> cores;            // percent per core
    uint64_t memTotal = 0, memUsed = 0, memCache = 0;
    uint64_t swapTotal = 0, swapUsed = 0;
    double rxRate = 0, txRate = 0;  // bytes per second, all non-loopback links
    uint64_t rxTotal = 0, txTotal = 0;
    double temp = -1;               // hottest CPU reading, -1 when none
    QList<Sensor> sensors;
    QList<Fan> fans;
    QList<ProcessInfo> processes;   // every process with a delta, unsorted
    double load1 = 0, load5 = 0, load15 = 0;
    double uptime = 0;
    int processCount = 0;
};

class Sampler {
public:
    explicit Sampler(const QString &root = "/");

    // Takes a reading. Rates need a previous reading, so the first call
    // returns them as zero.
    Snapshot sample(bool withProcesses = true);

    static QString formatBytes(double bytes);

private:
    QString path(const QString &relative) const { return m_root + relative; }
    QByteArray read(const QString &relative) const;
    void readCpu(Snapshot &s);
    void readMemory(Snapshot &s);
    void readNetwork(Snapshot &s, double seconds);
    void readSensors(Snapshot &s);
    void readProcesses(Snapshot &s, uint64_t totalDelta);
    void readLoad(Snapshot &s);

    QString m_root;
    long m_pageSize = 4096;
    int m_coreCount = 1;
    QList<uint64_t> m_prevTotal, m_prevIdle;    // index 0 is the aggregate line
    uint64_t m_lastTotalDelta = 0;
    uint64_t m_prevRx = 0, m_prevTx = 0;
    int64_t m_prevMs = 0;
    QHash<int, uint64_t> m_prevTicks;
};
