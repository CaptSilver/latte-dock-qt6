/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

//! qmltestrunner for libplasma releases that ship no on-disk QML module for
//! org.kde.plasma.plasmoid or org.kde.plasma.configuration. Those releases register the
//! types from C++ the first time a shell asks for an applet's item or opens a config view,
//! which never happens under the stock runner. This one makes libplasma run that same
//! registration before any QML loads, so the tests get the real types rather than stand-ins.
//! Everything else is the stock runner: same entry point, same name, same arguments.
//!
//! It has to be a runner and cannot be a QML plugin: the engine calls a plugin's
//! registerTypes() on its type-loader thread, and libplasma's registration builds a
//! QQmlEngine, which only works on the application thread.
//!
//! How the registration is triggered, and why that is safe, is explained in
//! plasmoidregistration.h. If a later libplasma moves the registration, requireType() below
//! stops the runner with a fatal error naming the missing type instead of letting every import
//! in the QML tests fail one by one.

#include "../plasmoidregistration.h"

#include <QQmlEngine>
#include <cstdio>
#include <QtQuickTest/quicktest.h>

namespace {

void requireType(const char *uri, const char *name)
{
    if (qmlTypeId(uri, 2, 0, name) == -1) {
        // Qt Test's message handler drops output this early, so say it on stderr first.
        std::fprintf(stderr, "FATAL: libplasma did not register %s in %s\n", name, uri);
        qFatal("libplasma did not register %s in %s", name, uri);
    }
}

#if !HAVE_PLASMOID_QML_MODULE
void registerPlasmoidModule()
{
    PlasmaRegistration::triggerPlasmoidModule();

    for (const char *name : {"Plasmoid", "Containment", "PlasmoidItem", "ContainmentItem", "WallpaperItem"}) {
        requireType("org.kde.plasma.plasmoid", name);
    }
}
#endif

#if !HAVE_PLASMA_CONFIGURATION_QML_MODULE
void registerConfigurationModule()
{
    PlasmaRegistration::triggerConfigurationModule();

    for (const char *name : {"ConfigModel", "ConfigCategory"}) {
        requireType("org.kde.plasma.configuration", name);
    }
}
#endif

}

class Setup : public QObject
{
    Q_OBJECT

public Q_SLOTS:
    void applicationAvailable()
    {
#if !HAVE_PLASMOID_QML_MODULE
        registerPlasmoidModule();
#endif
#if !HAVE_PLASMA_CONFIGURATION_QML_MODULE
        registerConfigurationModule();
#endif
    }
};

int main(int argc, char **argv)
{
    Setup setup;
    return quick_test_main_with_setup(argc, argv, "qmltestrunner", nullptr, &setup);
}

#include "main.moc"
