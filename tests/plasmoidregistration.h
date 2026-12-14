/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LATTETESTS_PLASMOIDREGISTRATION_H
#define LATTETESTS_PLASMOIDREGISTRATION_H

// Before libplasma 6.5 org.kde.plasma.plasmoid and org.kde.plasma.configuration are not QML
// modules on disk. libplasma registers their types from C++ the first time a shell asks for an
// applet's item or opens a config view, so anything that wants those types on such a release has
// to trigger that itself. The registration is not exposed as a function; this reaches it through
// the code paths that call it. Releases that install the modules register nothing this way, so a
// caller must know the module is absent before relying on a trigger: alternativescreateapplettest
// finds out at run time by trying the import, the QML test runner at build time from the
// HAVE_*_QML_MODULE definitions.
//
// triggerConfigurationModule() is only for the QML test runner, which defines
// HAVE_PLASMA_CONFIGURATION_QML_MODULE; other includers get the plasmoid trigger alone.

#include "../app/plasmascreenid.h"

#include <KPluginMetaData>
#include <Plasma/Containment>
#include <Plasma/Corona>
#include <PlasmaQuick/AppletQuickItem>
#if defined(HAVE_PLASMA_CONFIGURATION_QML_MODULE) && !HAVE_PLASMA_CONFIGURATION_QML_MODULE
#include <PlasmaQuick/ConfigView>
#endif

namespace PlasmaRegistration {

//! Plasma::Corona is abstract; nothing here ever asks it for a screen.
class PackagelessCorona : public Plasma::Corona
{
public:
    QRect screenGeometry(Latte::PlasmaScreenId) const override
    {
        return {};
    }
};

//! Makes libplasma register org.kde.plasma.plasmoid. There is no public function for it:
//! AppletQuickItem::itemForApplet registers the module before it looks at the applet. A
//! containment with no package is the cheapest thing to hand it. The package is empty, so the
//! main script path is empty, the QQmlComponent fails to load, the error page is looked up in
//! the Corona's package (also empty) and fails the same way, and nullptr comes back. Every
//! pointer on that path is non-null and the component exists even in its error state, so the
//! behaviour is defined with or without assertions compiled in. That is why the return value is
//! ignored. libplasma logs "File name empty!" and "error when loading applet" on the way.
//!
//! The type check is the only signal that libplasma still registers this way, so callers must
//! ask the QML type system for the types they need once this returns.
inline void triggerPlasmoidModule()
{
    PackagelessCorona corona;
    Plasma::Containment containment(&corona, KPluginMetaData(), QVariantList());
    PlasmaQuick::AppletQuickItem::itemForApplet(&containment);
}

#if defined(HAVE_PLASMA_CONFIGURATION_QML_MODULE) && !HAVE_PLASMA_CONFIGURATION_QML_MODULE
//! The ConfigView constructor registers the module before init(), which returns early with a
//! warning for a containment whose plugin metadata is invalid, so no config model is loaded.
inline void triggerConfigurationModule()
{
    PackagelessCorona corona;
    Plasma::Containment containment(&corona, KPluginMetaData(), QVariantList());
    PlasmaQuick::ConfigView view(&containment);
}
#endif

}

#endif
