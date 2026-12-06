#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

#include "guard.h"
#include "monitor.h"
#include "sampler.h"
#include "theme.h"
#include "translator.h"

// A fake root with just enough of /proc and /sys for the sampler and guard.
class FakeRoot {
public:
    QTemporaryDir dir;
    void write(const QString &relative, const QByteArray &contents) {
        const QString file = dir.path() + relative;
        QDir().mkpath(QFileInfo(file).absolutePath());
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(contents);
    }
    QByteArray read(const QString &relative) {
        QFile f(dir.path() + relative);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    QString path() const { return dir.path(); }
};

class PulsoTests : public QObject {
    Q_OBJECT

private slots:
    void cpuPercentFromTwoReadings() {
        FakeRoot root;
        root.write("/proc/stat", "cpu  100 0 100 800 0 0 0 0 0 0\ncpu0 50 0 50 400 0 0 0 0 0 0\ncpu1 50 0 50 400 0 0 0 0 0 0\n");
        Sampler s(root.path());
        QCOMPARE(s.sample(false).cpu, 0.0);
        // 100 more busy ticks out of 200: half the machine.
        root.write("/proc/stat", "cpu  150 0 150 900 0 0 0 0 0 0\ncpu0 100 0 100 400 0 0 0 0 0 0\ncpu1 50 0 50 500 0 0 0 0 0 0\n");
        const Snapshot snap = s.sample(false);
        QCOMPARE(snap.cpu, 50.0);
        QCOMPARE(snap.cores.size(), 2);
        QCOMPARE(snap.cores[0], 100.0);
        QCOMPARE(snap.cores[1], 0.0);
    }

    void memoryUsesAvailable() {
        FakeRoot root;
        root.write("/proc/meminfo", "MemTotal:  1000 kB\nMemFree: 100 kB\nMemAvailable: 400 kB\nBuffers: 10 kB\nCached: 90 kB\nSwapTotal: 200 kB\nSwapFree: 150 kB\n");
        const Snapshot snap = Sampler(root.path()).sample(false);
        QCOMPARE(snap.memTotal, 1000ull * 1024);
        QCOMPARE(snap.memUsed, 600ull * 1024);
        QCOMPARE(snap.swapUsed, 50ull * 1024);
    }

    void networkSkipsLoopback() {
        FakeRoot root;
        auto dev = [&](int lo, int wl) {
            root.write("/proc/net/dev", QString("Inter-|\n face |bytes\n    lo: %1 0 0 0 0 0 0 0 %1 0 0 0 0 0 0 0\n"
                                                "wlan0: %2 0 0 0 0 0 0 0 %2 0 0 0 0 0 0 0\n").arg(lo).arg(wl).toUtf8());
        };
        dev(0, 1000);
        Sampler s(root.path());
        s.sample(false);
        QThread::msleep(100);
        dev(999999, 2000);
        const Snapshot snap = s.sample(false);
        QCOMPARE(snap.rxTotal, 2000ull);
        QVERIFY(snap.rxRate > 1000 && snap.rxRate < 20000);   // 1000 B in ~0.1 s
    }

    void temperaturePrefersCpuDriver() {
        FakeRoot root;
        root.write("/sys/class/hwmon/hwmon0/name", "BAT0\n");
        root.write("/sys/class/hwmon/hwmon0/temp1_input", "99000\n");
        root.write("/sys/class/hwmon/hwmon1/name", "coretemp\n");
        root.write("/sys/class/hwmon/hwmon1/temp1_input", "61000\n");
        root.write("/sys/class/hwmon/hwmon1/temp1_label", "Package id 0\n");
        root.write("/sys/class/hwmon/hwmon1/temp2_input", "64000\n");
        root.write("/sys/class/hwmon/hwmon2/name", "applesmc\n");
        root.write("/sys/class/hwmon/hwmon2/fan1_input", "2000\n");
        root.write("/sys/class/hwmon/hwmon2/fan1_label", "Exhaust\n");
        const Snapshot snap = Sampler(root.path()).sample(false);
        QCOMPARE(snap.temp, 64.0);
        QCOMPARE(snap.sensors.size(), 2);
        QCOMPARE(snap.sensors[0].label, QString("Package id 0"));
        QCOMPARE(snap.fans.size(), 1);
        QCOMPARE(snap.fans[0].rpm, 2000);
    }

    void temperatureFallsBackToThermalZone() {
        FakeRoot root;
        root.write("/sys/class/thermal/thermal_zone0/temp", "47000\n");
        root.write("/sys/class/thermal/thermal_zone0/type", "acpitz\n");
        QCOMPARE(Sampler(root.path()).sample(false).temp, 47.0);
    }

    void processCpuAndNamesWithSpaces() {
        FakeRoot root;
        auto stat = [&](int total, int ticks) {
            root.write("/proc/stat", QString("cpu  %1 0 0 0 0 0 0 0\ncpu0 %1 0 0 0\ncpu1 0 0 0 0\n").arg(total).toUtf8());
            root.write("/proc/42/stat", QString("42 (Web Content (x)) S 1 1 1 0 -1 0 0 0 0 0 %1 0 0 0 20 0 1 0 0 0 25 0").arg(ticks).toUtf8());
        };
        stat(1000, 100);
        Sampler s(root.path());
        s.sample();
        stat(1200, 200);   // 100 ticks of 200 total over 2 cores: one full core
        const Snapshot snap = s.sample();
        QCOMPARE(snap.processes.size(), 1);
        QCOMPARE(snap.processes[0].name, QString("Web Content (x)"));
        QCOMPARE(snap.processes[0].cpu, 100.0);
        QVERIFY(snap.processes[0].rss > 0);
    }

    void topGroupsByName() {
        QList<ProcessInfo> list{{1, "chromium", 10, 100}, {2, "chromium", 5, 300}, {3, "foot", 30, 50}};
        const QVariantList cpu = Monitor::top(list, true, 5);
        QCOMPARE(cpu.size(), 2);
        QCOMPARE(cpu[0].toMap()["name"].toString(), QString("foot"));
        const QVariantList mem = Monitor::top(list, false, 1);
        QCOMPARE(mem[0].toMap()["name"].toString(), QString("chromium"));
        QCOMPARE(mem[0].toMap()["count"].toInt(), 2);
        QCOMPARE(mem[0].toMap()["rss"].toDouble(), 400.0);
    }

    void guardCutsWhenHotAndRecoversWhenCool() {
        int cap = Guard::nextCap(100, 90, 85, 25);
        QCOMPARE(cap, 75);                                     // 5 °C over: 25 points
        QCOMPARE(Guard::nextCap(cap, 83, 85, 25), cap);        // inside the margin: hold
        QCOMPARE(Guard::nextCap(cap, 70, 85, 25), cap + 3);
        QCOMPARE(Guard::nextCap(30, 120, 85, 25), 25);         // never below the slowest core's minimum
        QCOMPARE(Guard::nextCap(100, 40, 85, 25), 100);
    }

    static void fakeCore(FakeRoot &root, int core, int min, int max, int current) {
        const QString base = QString("/sys/devices/system/cpu/cpu%1/cpufreq/").arg(core);
        root.write(base + "scaling_max_freq", QByteArray::number(current) + "\n");
        root.write(base + "cpuinfo_max_freq", QByteArray::number(max) + "\n");
        root.write(base + "cpuinfo_min_freq", QByteArray::number(min) + "\n");
    }
    static int ceiling(FakeRoot &root, int core) {
        return root.read(QString("/sys/devices/system/cpu/cpu%1/cpufreq/scaling_max_freq").arg(core)).trimmed().toInt();
    }
    static void configure(FakeRoot &root, bool enabled, int limit) {
        GuardConfig c;
        c.enabled = enabled;
        c.limit = limit;
        QVERIFY(c.write(root.path() + "/etc/pulso/guard.conf"));
    }
    static Guard makeGuard(FakeRoot &root) {
        return Guard(root.path(), root.path() + "/etc/pulso/guard.conf", root.path() + "/run/guard.json",
                     root.path() + "/var/lib/pulso/baseline");
    }

    void guardSlowsHybridCoresEvenly() {
        FakeRoot root;
        fakeCore(root, 0, 800000, 4800000, 4800000);   // P-core
        fakeCore(root, 1, 800000, 3600000, 3600000);   // E-core
        configure(root, true, 80);
        Guard g = makeGuard(root);
        QCOMPARE(g.step(85), 75);
        QCOMPARE(ceiling(root, 0), 3600000);           // 75% of 4.8 GHz
        QCOMPARE(ceiling(root, 1), 2700000);           // 75% of 3.6 GHz
        const GuardStatus s = GuardStatus::read(root.path() + "/run/guard.json");
        QVERIFY(s.running && s.enabled && s.throttling);
        QCOMPARE(s.capPercent, 75);
    }

    void guardNeverRaisesAnotherToolsCeiling() {
        FakeRoot root;
        fakeCore(root, 0, 800000, 3200000, 2400000);   // TLP capped it at 2.4 GHz
        configure(root, true, 80);
        Guard g = makeGuard(root);
        g.step(90);
        QVERIFY(ceiling(root, 0) < 2400000);
        while (g.step(60) < 100) {}
        QCOMPARE(ceiling(root, 0), 2400000);           // back to TLP's choice, not 3.2 GHz
        g.restore();
        QCOMPARE(ceiling(root, 0), 2400000);

        // At full speed it follows the system: TLP on AC raises the ceiling.
        fakeCore(root, 0, 800000, 3200000, 3200000);
        g.step(60);
        g.step(90);
        while (g.step(60) < 100) {}
        QCOMPARE(ceiling(root, 0), 3200000);
    }

    void guardTurnedOffGivesSpeedBack() {
        FakeRoot root;
        fakeCore(root, 0, 800000, 3200000, 3200000);
        configure(root, true, 80);
        Guard g = makeGuard(root);
        g.step(95);
        QVERIFY(ceiling(root, 0) < 3200000);
        configure(root, false, 80);
        QCOMPARE(g.step(95), 100);
        QCOMPARE(ceiling(root, 0), 3200000);
        QVERIFY(!QFileInfo::exists(root.path() + "/var/lib/pulso/baseline"));
    }

    void guardHoldsItsCeilingAgainstOtherTools() {
        FakeRoot root;
        fakeCore(root, 0, 800000, 3200000, 3200000);
        configure(root, true, 80);
        Guard g = makeGuard(root);
        QCOMPARE(g.step(85), 75);
        QCOMPARE(ceiling(root, 0), 2400000);
        // thermald finishes its own throttling and puts the maximum back.
        fakeCore(root, 0, 800000, 3200000, 3200000);
        g.step(78);                                    // inside the margin: hold at 75%
        QCOMPARE(ceiling(root, 0), 2400000);
        // Someone cools harder: leave their lower ceiling alone.
        fakeCore(root, 0, 800000, 3200000, 1600000);
        g.step(78);
        QCOMPARE(ceiling(root, 0), 1600000);
        // Cooled down: the guard's own ceiling is gone, so there's nothing of
        // its own to give back; the other tool restores theirs.
        while (g.step(60) < 100) {}
        QCOMPARE(ceiling(root, 0), 1600000);
    }

    void guardStepsUnderTheTurboRangeOnOldIntel() {
        FakeRoot root;
        fakeCore(root, 0, 800000, 3200000, 3200000);
        configure(root, true, 80);
        Guard g = makeGuard(root);
        // Like intel_pstate without HWP: anything above the 1.9 GHz base,
        // short of the maximum, becomes the maximum.
        g.writeFile = [](const QString &file, int khz) {
            QFile f(file);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(QByteArray::number(khz > 1900000 && khz < 3200000 ? 3200000 : khz));
        };
        auto underRange = [&] { const int c = ceiling(root, 0); return c <= 1900000 && c > 1800000; };
        QCOMPARE(g.step(81), 95);                      // asks for 3.04 GHz
        QVERIFY(underRange());                         // gets the highest value that holds, within 100 MHz
        const int held = ceiling(root, 0);
        g.step(78);
        QCOMPARE(ceiling(root, 0), held);              // and keeps it, without searching again
        QCOMPARE(g.step(95), 70);                      // 2.24 GHz is in the range too
        QCOMPARE(ceiling(root, 0), held);
        g.step(100);
        QVERIFY(ceiling(root, 0) < 1900000);           // below the range it's exact
        while (g.step(60) < 100) {}
        QCOMPARE(ceiling(root, 0), 3200000);
    }

    void guardRecoversAfterACrash() {
        FakeRoot root;
        fakeCore(root, 0, 800000, 3200000, 3200000);
        configure(root, true, 80);
        {
            Guard g = makeGuard(root);
            g.step(99);                                // crash while holding back: no restore()
        }
        QVERIFY(ceiling(root, 0) < 3200000);
        Guard next = makeGuard(root);                  // the service restarts
        QCOMPARE(ceiling(root, 0), 3200000);
        QCOMPARE(next.baseline(), QList<int>{3200000});
    }

    void guardUnsupportedWithoutCpufreq() {
        FakeRoot root;
        root.write("/sys/devices/system/cpu/cpu0/topology/core_id", "0\n");
        QVERIFY(!Guard::supported(root.path()));
        QVERIFY(!makeGuard(root).available());
    }

    void networkSkipsVpnTunnels() {
        FakeRoot root;
        root.write("/proc/net/dev", "h\nh\n  wlan0: 1000 0 0 0 0 0 0 0 500 0 0 0 0 0 0 0\n"
                                    "    wg0: 900 0 0 0 0 0 0 0 400 0 0 0 0 0 0 0\n"
                                    "tailscale0: 800 0 0 0 0 0 0 0 300 0 0 0 0 0 0 0\n");
        QCOMPARE(Sampler(root.path()).sample(false).rxTotal, 1000ull);
    }

    void demoHasNoRealData() {
        const Snapshot s = Monitor::demoSnapshot(3);
        QVERIFY(s.cpu > 0 && s.temp > 0 && !s.processes.isEmpty());
        QCOMPARE(Monitor::top(s.processes, false, 1).first().toMap()["name"].toString(), QString("chromium"));
    }

    void guardConfigClampsLimit() {
        QTemporaryDir dir;
        QFile f(dir.path() + "/guard.conf");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("enabled=1\nlimit=300\n");
        f.close();
        const GuardConfig c = GuardConfig::read(f.fileName());
        QVERIFY(c.enabled);
        QCOMPARE(c.limit, GuardConfig::maxLimit);
    }

    void formatsBytes() {
        QCOMPARE(Sampler::formatBytes(512), QString("512 B"));
        QCOMPARE(Sampler::formatBytes(1536), QString("1.5 KB"));
        QCOMPARE(Sampler::formatBytes(3.0 * 1024 * 1024 * 1024), QString("3.0 GB"));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QString("#EE6A33"));   // gt1-editor's orange off Omarchy
    }

    void translatorFollowsLanguage() {
        QTemporaryDir dir;
        QFile lang(dir.path() + "/language");
        QVERIFY(lang.open(QIODevice::WriteOnly));
        lang.write("pt-BR\n");
        lang.close();
        Translator t(lang.fileName(), QString(SRCDIR) + "/../src/i18n");
        QCOMPARE(t.translate("Main", "Memory"), QString("Memória"));
        QCOMPARE(t.translate("Main", "%n cores", nullptr, 4), QString("%n núcleos"));
    }
};

QTEST_MAIN(PulsoTests)
#include "pulso_tests.moc"
