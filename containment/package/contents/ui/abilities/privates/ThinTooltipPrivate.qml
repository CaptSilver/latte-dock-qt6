/*
    SPDX-FileCopyrightText: 2021 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.7

import org.kde.latte.abilities.host 0.1 as AbilityHost

import "../../../code/AppletLayouts.js" as AppletLayouts

AbilityHost.ThinTooltip {
    id: _tooltip
    property Item layouts: null
    property QtObject view: null

    property bool showIsBlockedFromApplet: false

    //! do not update during dragging/moving applets inConfigureAppletsMode
    readonly property bool isBindingUpdateEnabled: !(root.dragOverlay && root.dragOverlay.pressed)

    Binding{
        target: _tooltip
        property: "showIsBlockedFromApplet"
        when: isBindingUpdateEnabled
        restoreMode: Binding.RestoreNone
        value: {
            return AppletLayouts.findItem(layouts, appletItem => appletItem.isExpanded
                                          || (appletItem.communicator
                                              && appletItem.communicator.thinTooltipIsSupported
                                              && appletItem.communicator.bridge.thinTooltip.client.local.showIsBlocked)) !== null;
        }
    }

}
