#pragma once

#include <QList>
#include <QString>
#include <functional>

// Keeps the CPU under a chosen temperature by lowering the highest frequency
// the kernel may pick (cpufreq scaling_max_freq) while it runs hot, and
// giving it back as it cools. It works with any cpufreq driver
// (intel_cpufreq, intel_pstate, acpi-cpufreq, amd-pstate) and runs as root
// in the pulso-guard service; the window only edits its config file.
//
// The ceiling is a percentage applied to each core's own top speed, so
// hybrid CPUs (Intel P- and E-cores) are slowed evenly, and 100% means the
// ceiling that was in place before the guard acted, so a lower limit set by
// TLP, auto-cpufreq or the user is never raised.
struct GuardConfig {
    bool enabled = false;
    int limit = 85;        // °C

    static constexpr int minLimit = 50;
    static constexpr int maxLimit = 100;
    static GuardConfig read(const QString &file);
    bool write(const QString &file) const;   // atomic: beside, then rename
};

struct GuardStatus {
    bool running = false;   // a fresh status file exists
    bool enabled = false;
    int limit = 85;
    int capPercent = 100;   // the current ceiling, as a share of the usual one
    bool throttling = false;
    double temp = -1;

    static GuardStatus read(const QString &file, qint64 maxAgeMs = 5000);
};

class Guard {
public:
    // Paths are parameters so tests can run it against a fake /sys.
    explicit Guard(const QString &root = "/", const QString &configFile = "/etc/pulso/guard.conf",
                   const QString &statusFile = "/run/pulso/guard.json",
                   const QString &baselineFile = "/var/lib/pulso/baseline");

    // Whether this machine lets anyone limit the CPU's frequency at all
    // (virtual machines and some ARM boards don't).
    static bool supported(const QString &root = "/");

    // One control step for the current temperature; returns the new ceiling
    // in percent. Above the limit it cuts hard, below the limit minus a
    // margin it climbs back gently, so clocks and fans don't saw up and down.
    int step(double temp);

    // Between steps: puts the ceiling back if another tool raised it.
    void hold() { if (m_cap < 100) apply(); }

    // Puts every core's ceiling back to what it was before the guard acted.
    void restore();

    bool available() const { return !m_cores.isEmpty(); }
    int cap() const { return m_cap; }
    QList<int> baseline() const;

    // The control law alone, in percent, without touching sysfs.
    static int nextCap(int cap, double temp, int limit, int floor);

    // Tests stand in for the kernel's quirks here.
    std::function<void(const QString &file, int khz)> writeFile;

private:
    struct Core {
        QString file;       // scaling_max_freq
        int min = 0, max = 0, baseline = 0;
        int written = 0;    // what the guard last wrote, 0 for nothing
        // Older Intel CPUs (no HWP) under intel_pstate turn any ceiling
        // between the base and the turbo frequency into full turbo. The
        // lowest such value seen; the guard stays below it.
        int snapsFrom = 0;
    };
    // Writes a ceiling and checks it held; steps down 100 MHz at a time past
    // a range the kernel rounds up. Returns what the core actually holds.
    int writeCeiling(Core &c, int target);
    // Writes the ceiling for m_cap. thermald and others write the same file,
    // so while limiting it re-asserts the ceiling if someone raised it, but
    // leaves it if someone lowered it further (they are cooling harder); and
    // giving speed back only touches a core still holding the guard's value.
    void apply(bool force = false);
    void adoptBaseline();
    void saveBaseline() const;
    void writeStatus(const GuardConfig &config, double temp);

    QString m_configFile, m_statusFile, m_baselineFile;
    QList<Core> m_cores;
    int m_cap = 100;
    int m_floor = 0;        // lowest useful percentage: the slowest core's minimum
};
