// pulso — temperature, CPU, memory, network and the hungriest processes,
// with a guard that keeps the CPU under a chosen temperature.

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <unistd.h>

#include "guard.h"
#include "monitor.h"
#include "sampler.h"
#include "theme.h"
#include "translator.h"

namespace {

std::atomic_bool stopRequested{false};
void requestStop(int) { stopRequested = true; }

QJsonObject brief(const Snapshot &s) {
    const GuardStatus g = GuardStatus::read("/run/pulso/guard.json");
    return {
        {"cpu", qRound(s.cpu * 10) / 10.0},
        {"mem", s.memTotal ? qRound(1000.0 * s.memUsed / s.memTotal) / 10.0 : 0},
        {"memUsed", double(s.memUsed)},
        {"memTotal", double(s.memTotal)},
        {"temp", qRound(s.temp * 10) / 10.0},
        {"rx", qRound(s.rxRate)},
        {"tx", qRound(s.txRate)},
        {"guard", g.running && g.enabled},
        {"limit", g.limit},
        {"throttling", g.running && g.throttling},
        {"cap", g.capPercent},
    };
}

// `pulso stream`: one JSON line every interval for the bar widget. It stops
// on its own when the bar goes away, because writing to a closed pipe fails.
int stream(int intervalMs) {
    Sampler sampler;
    sampler.sample(false);
    QThread::msleep(300);
    while (true) {
        const QByteArray line = QJsonDocument(brief(sampler.sample(false))).toJson(QJsonDocument::Compact) + "\n";
        if (std::fwrite(line.constData(), 1, line.size(), stdout) != size_t(line.size()) || std::fflush(stdout) != 0)
            return 0;
        QThread::msleep(intervalMs);
    }
}

int status() {
    Sampler sampler;
    sampler.sample(false);
    QThread::msleep(500);
    std::puts(QJsonDocument(brief(sampler.sample(false))).toJson(QJsonDocument::Indented).constData());
    return 0;
}

// `pulso guard`: the root service. Restores the usual speed when it stops, so
// a stopped service never leaves the machine slowed down.
int guard() {
    if (geteuid() != 0) {
        std::fputs("pulso guard must run as root (it is the pulso-guard service)\n", stderr);
        return 1;
    }
    Guard g;
    if (!g.available()) {
        // Not an error worth restarting for: the machine has nothing to limit.
        std::fputs("pulso guard: this system exposes no cpufreq scaling_max_freq; nothing to do\n", stderr);
        return 0;
    }
    std::signal(SIGTERM, requestStop);
    std::signal(SIGINT, requestStop);
    Sampler sampler;
    while (!stopRequested) {
        g.step(sampler.sample(false).temp);
        // thermald raises the ceiling when its own throttling ends; checking
        // four times a second keeps those bursts of full speed short.
        for (int i = 0; i < 4 && !stopRequested; ++i) {
            QThread::msleep(250);
            g.hold();
        }
    }
    g.restore();
    std::remove("/run/pulso/guard.json");
    return 0;
}

// `pulso guard-set on|off <°C>`: run through pkexec by the window. The
// service only runs while the limit is on, so nothing runs as root unless
// the person asked for it.
int guardSet(const QStringList &args) {
    if (geteuid() != 0) {
        std::fputs("pulso guard-set must run as root (through pkexec)\n", stderr);
        return 1;
    }
    bool ok = false;
    GuardConfig c;
    c.enabled = args.value(0) == "on";
    c.limit = args.value(1).toInt(&ok);
    if ((args.value(0) != "on" && args.value(0) != "off") || !ok || c.limit < GuardConfig::minLimit ||
        c.limit > GuardConfig::maxLimit) {
        std::fprintf(stderr, "usage: pulso guard-set on|off <%d-%d>\n", GuardConfig::minLimit, GuardConfig::maxLimit);
        return 2;
    }
    if (c.enabled && !Guard::supported()) {
        std::fputs("this computer does not let programs limit the CPU speed (no cpufreq)\n", stderr);
        return 1;
    }
    if (!c.write("/etc/pulso/guard.conf")) {
        std::fputs("could not write /etc/pulso/guard.conf\n", stderr);
        return 1;
    }
    QProcess systemctl;
    systemctl.start("systemctl", {c.enabled ? "enable" : "disable", "--now", "pulso-guard.service"});
    if (!systemctl.waitForFinished(20000) || systemctl.exitCode() != 0) {
        std::fprintf(stderr, "systemctl: %s\n", systemctl.readAllStandardError().trimmed().constData());
        return 1;
    }
    return 0;
}

// `pulso install-bar`: puts the widget in the Omarchy bar, just before the
// battery. The package runs it for everyone logged in, and an autostart entry
// runs it at each login, so new users get it and updates reach every copy.
// Once placed it is never placed again: if someone takes it off the bar,
// it stays off (`--force` puts it back).
int installBar(const QStringList &args) {
    const bool force = args.contains("--force");
    const bool wait = args.contains("--wait");
    const QString home = QDir::homePath();
    if (!QFileInfo::exists(home + "/.config/omarchy")) {
        std::puts("Not an Omarchy desktop; nothing to do.");
        return 0;
    }

    // Started by systemd or autostart, PATH may lack Omarchy's commands.
    const QString omarchyBin = qEnvironmentVariable("OMARCHY_PATH", "/usr/share/omarchy") + "/bin";
    if (!qEnvironmentVariable("PATH").split(':').contains(omarchyBin))
        qputenv("PATH", (omarchyBin + ":" + qEnvironmentVariable("PATH")).toLocal8Bit());

    QString source = qEnvironmentVariable("PULSO_BAR_PLUGIN", "/usr/share/pulso/bar-plugin");
    const QString dest = home + "/.config/omarchy/plugins/pulso";
    QDir().mkpath(dest + "/i18n");
    bool changed = false;
    QDir src(source);
    QStringList files = src.entryList({"*.json", "*.qml"}, QDir::Files);
    for (const QString &f : QDir(source + "/i18n").entryList({"*.json"}, QDir::Files))
        files << "i18n/" + f;
    if (files.isEmpty()) {
        std::fprintf(stderr, "no bar plugin found in %s\n", qPrintable(source));
        return 1;
    }
    // Copy only what differs: the shell reloads the plugin on every write.
    for (const QString &f : files) {
        QFile in(src.filePath(f)), out(dest + "/" + f);
        if (!in.open(QIODevice::ReadOnly))
            continue;
        const QByteArray data = in.readAll();
        if (out.open(QIODevice::ReadOnly) && out.readAll() == data)
            continue;
        out.close();
        if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            out.write(data);
            changed = true;
        }
    }

    const QString marker = home + "/.local/state/pulso/bar-placed";
    if (QFileInfo::exists(marker) && !force) {
        std::puts(changed ? "Updated the pulso bar widget." : "The pulso bar widget is up to date.");
        return 0;
    }

    auto onBar = [&] {
        QFile shell(home + "/.config/omarchy/shell.json");
        return shell.open(QIODevice::ReadOnly) && shell.readAll().contains("\"pulso.bar\"");
    };
    auto run = [](const QStringList &command) {
        QProcess p;
        p.start(command.first(), command.mid(1));
        return p.waitForFinished(15000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    };
    // At login the shell may still be starting; give it up to a minute.
    for (int attempt = 0; attempt < (wait ? 30 : 1); ++attempt) {
        if (attempt)
            QThread::sleep(2);
        if (!onBar()) {
            run({"omarchy-shell", "shell", "rescanPlugins"});
            if (!run({"omarchy", "plugin", "enable", "pulso.bar", "--before", "omarchy.power"}))
                run({"omarchy", "plugin", "enable", "pulso.bar", "--section", "right"});
        }
        if (onBar()) {
            QDir().mkpath(QFileInfo(marker).absolutePath());
            QFile(marker).open(QIODevice::WriteOnly);
            std::puts("pulso is in the bar, next to the battery.");
            return 0;
        }
    }
    std::fputs("Could not reach the Omarchy shell; the widget will be placed at next login.\n", stderr);
    return 1;
}

// `pulso uninstall-bar`: takes the widget off the bar and removes its files.
int uninstallBar() {
    QProcess::execute("omarchy", {"plugin", "disable", "pulso.bar"});
    QDir(QDir::homePath() + "/.config/omarchy/plugins/pulso").removeRecursively();
    QFile::remove(QDir::homePath() + "/.local/state/pulso/bar-placed");
    return 0;
}

int usage() {
    std::puts("usage: pulso [open]                 the window\n"
              "       pulso status                 one reading as JSON\n"
              "       pulso stream [--interval ms] JSON lines for the bar widget\n"
              "       pulso install-bar [--force]  put the widget in the Omarchy bar\n"
              "       pulso uninstall-bar          take it off again\n"
              "       pulso guard                  the temperature guard service (root)\n"
              "       pulso guard-set on|off <°C>  change the guard (root, via pkexec)\n"
              "       pulso --demo                 the window with made-up readings");
    return 0;
}

}  // namespace

int main(int argc, char *argv[]) {
    const QString command = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    QStringList rest;
    for (int i = 2; i < argc; ++i)
        rest << QString::fromLocal8Bit(argv[i]);

    if (command == "stream") {
        const int at = rest.indexOf("--interval");
        return stream(std::clamp(at >= 0 ? rest.value(at + 1).toInt() : 2000, 250, 60000));
    }
    if (command == "status")
        return status();
    if (command == "guard")
        return guard();
    if (command == "guard-set")
        return guardSet(rest);
    if (command == "install-bar")
        return installBar(rest);
    if (command == "uninstall-bar")
        return uninstallBar();
    if (command == "help" || command == "--help" || command == "-h")
        return usage();

    // Dev aid: --screenshot renders offscreen, saves the window and quits.
    QString shotFile, shotSize = "1180x760";
    bool demo = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--demo"))
            demo = true;
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc)
            shotFile = QString::fromLocal8Bit(argv[++i]);
        else if (!std::strcmp(argv[i], "--size") && i + 1 < argc)
            shotSize = QString::fromLocal8Bit(argv[++i]);
    }
    if (!shotFile.isEmpty())
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    app.setApplicationName("pulso");
    app.setApplicationVersion("0.2.0");
    // Matches the window to pulso.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("pulso");
    app.setWindowIcon(QIcon::fromTheme("pulso"));

    for (const char *font : {":/fonts/SpaceGrotesk.ttf", ":/fonts/BarlowCondensed-Medium.ttf",
                             ":/fonts/BarlowCondensed-SemiBold.ttf", ":/fonts/IBMPlexMono-Regular.ttf"})
        QFontDatabase::addApplicationFont(font);
    QQuickStyle::setStyle("Material");

    // PULSO_LANGUAGE_FILE lets screenshots try a language without changing the desktop's.
    Translator translator(qEnvironmentVariable("PULSO_LANGUAGE_FILE"));
    app.installTranslator(&translator);
    // PULSO_THEME_DIR points the accent at another theme, for screenshots.
    Theme theme(qEnvironmentVariable("PULSO_THEME_DIR"));
    Sampler sampler;
    Monitor monitor(&sampler, demo);

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("monitor", &monitor);
    engine.load(QUrl("qrc:/qml/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    if (!shotFile.isEmpty()) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        const auto size = shotSize.split('x');
        if (size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        QTimer::singleShot(4200, window, [window, shotFile] {
            window->grabWindow().save(shotFile);
            QCoreApplication::quit();
        });
    }
    return app.exec();
}
