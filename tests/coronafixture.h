/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LATTETESTS_CORONAFIXTURE_H
#define LATTETESTS_CORONAFIXTURE_H

// Bringing up a real Latte::Corona also brings up ScreenPool and UniversalSettings, which open
// and write their rc files under the config location. Arm an XdgSandbox before the application
// object exists so that is not the developer's own ~/.config.

#include "xdgsandbox.h"
#include "../app/lattecorona.h"

//! The Corona owns a large graph; deleting it headlessly re-enters teardown
//! paths that assume a live shell, so every caller leaks it deliberately for
//! the process lifetime rather than risk an at-exit crash that masks results.
inline Latte::Corona *buildHeadlessCorona()
{
    return new Latte::Corona(false, QString(), QString(), 0, nullptr);
}

#endif
