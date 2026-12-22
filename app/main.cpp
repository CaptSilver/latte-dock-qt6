/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// local
#include "config-latte.h"
#include "apptypes.h"
#include "commandline.h"
#include "debugoutput.h"
#include "lattecorona.h"
#include "layouts/importer.h"
#include "templates/templatesmanager.h"
#include "tools/commontools.h"

// C++
#include <memory>
#include <csignal>

// Qt
#include <QApplication>
#include <QDebug>
#include <QQuickWindow>
#include <QCommandLineParser>
#include <QCommandLineOption>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDir>
#include <QFile>
#include <QLockFile>
#include <QSessionManager>
#include <QSharedMemory>
#include <QTextStream>

// KDE
#include <KCrash>
#include <KLocalizedString>
#include <KAboutData>
#include <KDBusService>
// KQuickAddons/QtQuickSettings removed: gone in KF6 (render backend now auto-configured)

inline void configureAboutData();
inline void detectPlatform(int argc, char **argv);

int main(int argc, char **argv)
{
    //Plasma scales itself to font DPI and Qt6 applies its own high-DPI scaling on top. The two
    //attributes that used to switch that off are no-ops now, so all that is left here is keeping
    //a stale device pixel ratio out of the environment for the processes we start.
    if (!qEnvironmentVariableIsSet("PLASMA_USE_QT_SCALING")) {
        qunsetenv("QT_DEVICE_PIXEL_RATIO");
    }

    QQuickWindow::setDefaultAlphaBuffer(true);

    qputenv("QT_WAYLAND_DISABLE_FIXED_POSITIONS", {});
    const bool qpaVariable = qEnvironmentVariableIsSet("QT_QPA_PLATFORM");
    detectPlatform(argc, argv);
    QApplication app(argc, argv);
    qunsetenv("QT_WAYLAND_DISABLE_FIXED_POSITIONS");

    if (!qpaVariable) {
        // don't leak the env variable to processes we start
        qunsetenv("QT_QPA_PLATFORM");
    }

    // KQuickAddons::QtQuickSettings::init() removed: gone in KF6 (render backend now auto-configured)

    KLocalizedString::setApplicationDomain("latte-dock");
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("latte-dock")));
    //protect from closing app when changing to "alternative session" and back
    app.setQuitOnLastWindowClosed(false);

    configureAboutData();

    QCommandLineParser parser;
    Latte::CommandLine::addOptions(parser);

    parser.process(app);

    if (parser.isSet(QStringLiteral("enable-autostart"))) {
        Latte::Layouts::Importer::enableAutostart();
    }

    if (parser.isSet(QStringLiteral("disable-autostart"))) {
        Latte::Layouts::Importer::disableAutostart();
        qGuiApp->exit();
        return 0;
    }

    //! print available-layouts
    if (parser.isSet(QStringLiteral("available-layouts"))) {
        Latte::CommandLine::printAvailable(Latte::Layouts::Importer::availableLayouts(),
                                           i18n("Available layouts that can be used to start Latte:"),
                                           i18n("There are no available layouts, during startup Default will be used."));
        qGuiApp->exit();
        return 0;
    }

    //! print available-layout-templates
    if (parser.isSet(QStringLiteral("available-layout-templates"))) {
        Latte::CommandLine::printAvailable(Latte::Layouts::Importer::availableLayoutTemplates(),
                                           i18n("Available layout templates found in your system:"),
                                           i18n("There are no available layout templates in your system."));
        qGuiApp->exit();
        return 0;
    }

    //! print available-dock-templates
    if (parser.isSet(QStringLiteral("available-dock-templates"))) {
        Latte::CommandLine::printAvailable(Latte::Layouts::Importer::availableViewTemplates(),
                                           i18n("Available dock templates found in your system:"),
                                           i18n("There are no available dock templates in your system."));
        qGuiApp->exit();
        return 0;
    }

    //! disable restore from session management
    //! Note: QGuiApplication::setFallbackSessionManagementEnabled removed in Qt6;
    //! session management handled differently (Wayland-only port).

    //! choose layout for startup
    Latte::CommandLine::StartupChoice startup;
    Latte::CommandLine::LayoutStore layoutStore;
    layoutStore.layoutExists = [](const QString &name) { return Latte::Layouts::Importer::layoutExists(name); };
    layoutStore.importLayout = [](const QString &file, const QString &suggestedName) { return Latte::Layouts::Importer::importLayoutHelper(file, suggestedName); };
    layoutStore.viewTemplates = []() { return Latte::Layouts::Importer::availableViewTemplates(); };
    layoutStore.emptyLayoutTemplatePath = []() { return Latte::Layouts::Importer::layoutTemplateSystemFilePath(QLatin1String(Latte::Templates::EMPTYLAYOUTTEMPLATENAME)); };

    if (Latte::CommandLine::chooseLayout(parser, layoutStore, startup) == Latte::CommandLine::StartupFailure::LayoutMissing) {
        qInfo() << i18nc("layout missing", "This layout doesn't exist in the system.");
        qGuiApp->exit();
        return 0;
    }

    //! --replace option
    QString username = QString::fromLocal8Bit(qgetenv("USER"));

    if (username.isEmpty())
        username = QString::fromLocal8Bit(qgetenv("USERNAME"));

    QLockFile lockFile {QDir::tempPath() + QStringLiteral("/latte-dock.") + username + QStringLiteral(".lock")};

    int timeout {100};

    if (parser.isSet(QStringLiteral("replace")) || parser.isSet(QStringLiteral("import-full"))) {
        qint64 pid{ -1};

        if (lockFile.getLockInfo(&pid, nullptr, nullptr)) {
            kill(static_cast<pid_t>(pid), SIGINT);
            timeout = -1;
        }
    }

    if (!lockFile.tryLock(timeout)) {
        QDBusInterface iface(QStringLiteral("org.kde.lattedock"), QStringLiteral("/Latte"), QString(), QDBusConnection::sessionBus());
        bool addview{parser.isSet(QStringLiteral("add-dock"))};
        bool importlayout{parser.isSet(QStringLiteral("import-layout"))};
        bool enableautostart{parser.isSet(QStringLiteral("enable-autostart"))};
        bool disableautostart{parser.isSet(QStringLiteral("disable-autostart"))};

        bool validaction{false};

        if (iface.isValid()) {
            if (addview) {
                validaction = true;
                iface.call(QStringLiteral("addView"), (uint)0, parser.value(QStringLiteral("add-dock")));
                qGuiApp->exit();
                return 0;
            } else if (importlayout) {
                validaction = true;
                QString suggestedname = parser.isSet(QStringLiteral("suggested-layout-name")) ? parser.value(QStringLiteral("suggested-layout-name")) : QString();
                iface.call(QStringLiteral("importLayoutFile"), parser.value(QStringLiteral("import-layout")), suggestedname);
                qGuiApp->exit();
                return 0;
            } else if (enableautostart || disableautostart){
                validaction = true;
            } else {
                // LayoutPage = 0
                iface.call(QStringLiteral("showSettingsWindow"), 0);
            }
        }

        if (!validaction) {
            qInfo() << i18n("An instance is already running!, use --replace to restart Latte");
        }

        qGuiApp->exit();
        return 0;
    }

    //! clear-cache option
    if (parser.isSet(QStringLiteral("clear-cache"))) {
        const QString cachePath = Latte::qmlDiskCachePath();

        if (Latte::clearQmlDiskCache(cachePath) > 0) {
            qInfo() << i18n("QML cache cleared in %1", cachePath);
        } else {
            qInfo() << i18n("No QML cache files found in %1", cachePath);
        }
    }

    //! import-full option
    if (parser.isSet(QStringLiteral("import-full"))) {
        bool imported = Latte::Layouts::Importer::importHelper(parser.value(QStringLiteral("import-full")));

        if (!imported) {
            qInfo() << i18n("The configuration cannot be imported");
            qGuiApp->exit();
            return 0;
        }
    }

    //! import-layout, memory usage and add-dock options
    if (Latte::CommandLine::resolveImports(parser, layoutStore, startup) == Latte::CommandLine::StartupFailure::ImportFailed) {
        qInfo() << i18n("The layout cannot be imported");
        qGuiApp->exit();
        return 0;
    }

    //! text filter for debug messages
    if (parser.isSet(QStringLiteral("debug-text"))) {
        Latte::DebugOutput::setMessageTextFilter(parser.value(QStringLiteral("debug-text")));
    }

    //! log file for debug output
    if (parser.isSet(QStringLiteral("log-file")) && !parser.value(QStringLiteral("log-file")).isEmpty()) {
        Latte::DebugOutput::setLogFile(parser.value(QStringLiteral("log-file")));
    }

    //! debug/mask options
    Latte::DebugOutput::installMessageHandler(Latte::DebugOutput::outputRequested(parser));

    auto signal_handler = [](int) {
        qGuiApp->exit();
    };

    std::signal(SIGKILL, signal_handler);
    std::signal(SIGINT, signal_handler);

    KCrash::setDrKonqiEnabled(true);
    KCrash::setFlags(KCrash::AutoRestart | KCrash::AlwaysDirectly);

    Latte::Corona corona(startup.defaultLayout, startup.layoutName, startup.addViewTemplateName, startup.memoryUsage);
    KDBusService service(KDBusService::Unique);

    return app.exec();
}

inline void configureAboutData()
{
    KAboutData about(QStringLiteral("lattedock")
                     , QStringLiteral("Latte Dock")
                     , QStringLiteral(VERSION)
                     , i18n("Latte is a dock based on plasma frameworks that provides an elegant and "
                            "intuitive experience for your tasks and plasmoids. It animates its contents "
                            "by using parabolic zoom effect and tries to be there only when it is needed."
                            "\n\n\"Art in Coffee\"")
                     , KAboutLicense::GPL_V2
                     , QStringLiteral("\251 2016-2017 Michail Vourlakos, Smith AR"));

    about.setHomepage(QStringLiteral(WEBSITE));
    about.setProgramLogo(QIcon::fromTheme(QStringLiteral("latte-dock")));
    about.setDesktopFileName(QStringLiteral("org.kde.latte-dock"));
    about.setProductName(QByteArray("lattedock"));

    // Authors
    about.addAuthor(QStringLiteral("Michail Vourlakos"), QString(), QStringLiteral("mvourlakos@gmail.com"));
    about.addAuthor(QStringLiteral("Smith AR"), QString(), QStringLiteral("audoban@openmailbox.org"));

    KAboutData::setApplicationData(about);
}

//! used the version provided by PW:KWorkspace
inline void detectPlatform(int argc, char **argv)
{
    if (qEnvironmentVariableIsSet("QT_QPA_PLATFORM")) {
        return;
    }

    for (int i = 0; i < argc; i++) {
        if (qstrcmp(argv[i], "-platform") == 0 ||
                qstrcmp(argv[i], "--platform") == 0 ||
                QByteArray(argv[i]).startsWith("-platform=") ||
                QByteArray(argv[i]).startsWith("--platform=")) {
            return;
        }
    }

    const QByteArray sessionType = qgetenv("XDG_SESSION_TYPE");

    if (sessionType.isEmpty()) {
        return;
    }

    if (sessionType == "wayland") {
        qputenv("QT_QPA_PLATFORM", "wayland");
    } else if (sessionType == "x11") {
        qputenv("QT_QPA_PLATFORM", "xcb");
    }
}
