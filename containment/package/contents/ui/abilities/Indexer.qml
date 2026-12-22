/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.7
import org.kde.plasma.plasmoid 2.0

import "./privates" as Ability

import "../../code/AppletLayouts.js" as AppletLayouts

Ability.IndexerPrivate {
    objectName: "IndexerAbilityHost"

    //! do not update during dragging/moving applets inConfigureAppletsMode
    updateIsBlocked: (root.dragOverlay && root.dragOverlay.pressed)
                     || layouter.appletsInParentChange

    function getClientBridge(index) {
        if (clientsBridges.length<=0) {
            return false;
        }

        var ibl = clientsBridges.length;

        for(var i=0; i<ibl; ++i) {
            if (clientsBridges[i].appletIndex === index) {
                return clientsBridges[i];
            }
        }

        return false;
    }

    function appletIdForVisibleIndex(itemVisibleIndex) {
        var appletItem = AppletLayouts.findItem(layouts, item => visibleIndexBelongsAtApplet(item, itemVisibleIndex));

        return appletItem && appletItem.applet ? appletItem.applet.plasmoid.id : -1;
    }
}
