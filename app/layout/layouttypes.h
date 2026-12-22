/*
    SPDX-FileCopyrightText: 2019 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LAYOUTTYPES_H
#define LAYOUTTYPES_H

// Qt
#include <QObject>

namespace Latte {
namespace Layout {
Q_NAMESPACE

enum BackgroundStyle
{
    ColorBackgroundStyle = 0,
    PatternBackgroundStyle
};
Q_ENUM_NS(BackgroundStyle);

}
}

#endif
