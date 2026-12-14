/*
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef ITEMHIT_H
#define ITEMHIT_H

// Qt
#include <QPointF>
#include <QQuickItem>

namespace Latte {

//! Answers whether @p position, given in @p reference coordinates, lies inside @p item.
//!
//! @p item may be null: PlasmaQuick::AppletQuickItem::itemForApplet() answers nullptr for an
//! applet whose destroyed() is already true and that has no item, which is what a right click
//! landing mid-removal sees. An applet without an item has nothing to hit, so that is false.
inline bool itemContainsPosition(QQuickItem *item, const QQuickItem *reference, const QPointF &position)
{
    if (!item) {
        return false;
    }

    return item->contains(item->mapFromItem(reference, position));
}

}

#endif
