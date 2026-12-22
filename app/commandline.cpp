/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "commandline.h"

// Qt
#include <QCommandLineOption>
#include <QDebug>

// KDE
#include <KLocalizedString>

namespace Latte {
namespace CommandLine {

static void addHiddenOption(QCommandLineParser &parser, const QString &name, const QString &description, const QString &valueName = QString())
{
    QCommandLineOption option(QStringList() << name);
    option.setDescription(description);
    option.setFlags(QCommandLineOption::HiddenFromHelp);

    if (!valueName.isEmpty()) {
        option.setValueName(valueName);
    }

    parser.addOption(option);
}

void addOptions(QCommandLineParser &parser)
{
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOptions({
                          {{QStringLiteral("r"), QStringLiteral("replace")}, i18nc("command line", "Replace the current Latte instance.")}
                          , {{QStringLiteral("d"), QStringLiteral("debug")}, i18nc("command line", "Show the debugging messages on stdout.")}
                          , {{QStringLiteral("cc"), QStringLiteral("clear-cache")}, i18nc("command line", "Clear qml cache. It can be useful after system upgrades.")}
                          , {QStringLiteral("enable-autostart"), i18nc("command line", "Enable autostart for this application")}
                          , {QStringLiteral("disable-autostart"), i18nc("command line", "Disable autostart for this application")}
                          , {QStringLiteral("default-layout"), i18nc("command line", "Import and load default layout on startup.")}
                          , {QStringLiteral("available-layouts"), i18nc("command line", "Print available layouts")}
                          , {QStringLiteral("available-dock-templates"), i18nc("command line", "Print available dock templates")}
                          , {QStringLiteral("available-layout-templates"), i18nc("command line", "Print available layout templates")}
                          , {QStringLiteral("layout"), i18nc("command line", "Load specific layout on startup."), i18nc("command line: load", "layout_name")}
                          , {QStringLiteral("import-layout"), i18nc("command line", "Import and load a layout."), i18nc("command line: import", "absolute_filepath")}
                          , {QStringLiteral("suggested-layout-name"), i18nc("command line", "Suggested layout name when importing a layout file"), i18nc("command line: import", "suggested_name")}
                          , {QStringLiteral("import-full"), i18nc("command line", "Import full configuration."), i18nc("command line: import", "file_name")}
                          , {QStringLiteral("add-dock"), i18nc("command line", "Add Dock/Panel"), i18nc("command line: add", "template_name")}
                          , {QStringLiteral("single"), i18nc("command line", "Single layout memory mode. Only one layout is active at any case.")}
                          , {QStringLiteral("multiple"), i18nc("command line", "Multiple layouts memory mode. Multiple layouts can be active at any time based on Activities running.")}
                      });

    //! START: Hidden options for Developer and Debugging usage
    addHiddenOption(parser, QStringLiteral("graphics"), QStringLiteral("Draw boxes around of the applets."));
    addHiddenOption(parser, QStringLiteral("with-window"), QStringLiteral("Open a window with much debug information"));
    addHiddenOption(parser, QStringLiteral("mask"), QStringLiteral("Show messages of debugging for the mask (Only useful to devs)."));
    addHiddenOption(parser, QStringLiteral("timers"), QStringLiteral("Show messages for debugging the timers (Only useful to devs)."));
    addHiddenOption(parser, QStringLiteral("spacers"), QStringLiteral("Show visual indicators for debugging spacers (Only useful to devs)."));
    addHiddenOption(parser, QStringLiteral("overloaded-icons"), QStringLiteral("Show visual indicators for debugging overloaded applets icons (Only useful to devs)."));
    addHiddenOption(parser, QStringLiteral("kwinedges"), QStringLiteral("Show visual window indicators for hidden screen edge windows."));
    addHiddenOption(parser, QStringLiteral("localgeometry"), QStringLiteral("Show visual window indicators for calculated local geometry."));
    addHiddenOption(parser, QStringLiteral("layouter"), QStringLiteral("Show visual debug tags for items sizes."));
    addHiddenOption(parser, QStringLiteral("debug-text"), QStringLiteral("Show only debug messages that contain specific text."),
                    i18nc("command line: debug-text", "filter_debug_text"));
    addHiddenOption(parser, QStringLiteral("input"), QStringLiteral("Show visual window indicators for calculated input mask."));
    addHiddenOption(parser, QStringLiteral("events-sink"), QStringLiteral("Show visual indicators for areas of EventsSink."));
    addHiddenOption(parser, QStringLiteral("log-file"), QStringLiteral("Forward debug output in a log text file."),
                    i18nc("command line: log-filepath", "filter_log_filepath"));
    //! END: Hidden options
}

void printAvailable(const QStringList &names, const QString &heading, const QString &noneMessage)
{
    if (names.count() > 0) {
        qInfo() << heading;

        for (const auto &name : names) {
            qInfo() << "     " << name;
        }
    } else {
        qInfo() << noneMessage;
    }
}

StartupFailure chooseLayout(const QCommandLineParser &parser, const LayoutStore &store, StartupChoice &choice)
{
    //! --default-layout option
    if (parser.isSet(QStringLiteral("default-layout"))) {
        choice.defaultLayout = true;
    } else if (parser.isSet(QStringLiteral("layout"))) {
        choice.layoutName = parser.value(QStringLiteral("layout"));

        if (!store.layoutExists(choice.layoutName)) {
            return StartupFailure::LayoutMissing;
        }
    }

    return StartupFailure::None;
}

StartupFailure resolveImports(const QCommandLineParser &parser, const LayoutStore &store, StartupChoice &choice)
{
    //! import-layout option
    if (parser.isSet(QStringLiteral("import-layout"))) {
        QString suggestedname = parser.isSet(QStringLiteral("suggested-layout-name")) ? parser.value(QStringLiteral("suggested-layout-name")) : QString();
        QString importedLayout = store.importLayout(parser.value(QStringLiteral("import-layout")), suggestedname);

        if (importedLayout.isEmpty()) {
            return StartupFailure::ImportFailed;
        }

        choice.layoutName = importedLayout;
    }

    //! memory usage option
    if (parser.isSet(QStringLiteral("multiple"))) {
        choice.memoryUsage = (int)(Latte::MemoryUsage::MultipleLayouts);
    } else if (parser.isSet(QStringLiteral("single"))) {
        choice.memoryUsage = (int)(Latte::MemoryUsage::SingleLayout);
    }

    //! add-dock usage option
    if (parser.isSet(QStringLiteral("add-dock"))) {
        QString viewTemplateName = parser.value(QStringLiteral("add-dock"));
        QStringList viewTemplates = store.viewTemplates();

        if (viewTemplates.contains(viewTemplateName)) {
            if (choice.layoutName.isEmpty()) {
                //! Clean layout template is applied and proper name is used
                QString emptytemplatepath = store.emptyLayoutTemplatePath();
                QString suggestedname = parser.isSet(QStringLiteral("suggested-layout-name")) ? parser.value(QStringLiteral("suggested-layout-name")) : viewTemplateName;
                QString importedLayout = store.importLayout(emptytemplatepath, suggestedname);

                if (importedLayout.isEmpty()) {
                    return StartupFailure::ImportFailed;
                }

                choice.layoutName = importedLayout;
            }

            choice.addViewTemplateName = viewTemplateName;
        }
    }

    return StartupFailure::None;
}

}
}
