/*
    SPDX-FileCopyrightText: 2026 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "startupplatform.h"

namespace Latte {
namespace StartupPlatform {

Decision decide(bool qpaPlatformIsSet, bool platformArgumentGiven, const QByteArray &sessionType)
{
    if (qpaPlatformIsSet || platformArgumentGiven) {
        return Decision::LeaveAlone;
    }

    if (sessionType == "wayland") {
        return Decision::UseWayland;
    }

    if (sessionType == "x11") {
        return Decision::RefuseX11;
    }

    return Decision::LeaveAlone;
}

bool hasPlatformArgument(int argc, char **argv)
{
    for (int i = 0; i < argc; i++) {
        if (qstrcmp(argv[i], "-platform") == 0 ||
                qstrcmp(argv[i], "--platform") == 0 ||
                QByteArray(argv[i]).startsWith("-platform=") ||
                QByteArray(argv[i]).startsWith("--platform=")) {
            return true;
        }
    }

    return false;
}

}
}
