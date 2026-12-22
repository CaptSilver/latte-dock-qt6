/*
    SPDX-FileCopyrightText: 2026 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef STARTUPPLATFORM_H
#define STARTUPPLATFORM_H

// Qt
#include <QByteArray>

namespace Latte {
namespace StartupPlatform {

enum class Decision {
    LeaveAlone, //!< the caller already chose a platform, or the session type says nothing
    UseWayland, //!< a Wayland session: select the wayland plugin
    RefuseX11   //!< an X11 session: there is no backend for it, do not start
};

//! What main() does about the Qt platform plugin, decided before QApplication exists.
//! An explicit choice (QT_QPA_PLATFORM or -platform) always wins, so the headless and
//! nested-compositor runs keep working whatever the session type says.
Decision decide(bool qpaPlatformIsSet, bool platformArgumentGiven, const QByteArray &sessionType);

//! -platform / --platform, separate or joined with '='. Scans from argv[0] like main() always has.
bool hasPlatformArgument(int argc, char **argv);

}
}

#endif
