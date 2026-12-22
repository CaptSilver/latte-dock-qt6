/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.7

import org.kde.latte.abilities.definition 0.1 as AbilityDefinition

import "../../../code/AppletLayouts.js" as AppletLayouts

AbilityDefinition.PositionShortcuts {
    id: _shortcutsprivate
    property Item layouts: null
    property bool updateIsBlocked: false

    readonly property bool unifiedGlobalShortcuts: appletIdStealingPositionShortcuts === -1

    property bool showAppletShortcutBadges: false
    property bool showMetaBadge: false
    property int applicationLauncherId: -1

    property int appletIdStealingPositionShortcuts: -1

    signal currentAppletStealingPositionShortcuts(int id);

    Binding {
        target: _shortcutsprivate
        property: "badges"
        when: !updateIsBlocked && shortcutsEngine
        restoreMode: Binding.RestoreNone
        value: shortcutsEngine ? shortcutsEngine.badgesForActivate : []
    }

    Binding {
        target: _shortcutsprivate
        property: "appletIdStealingPositionShortcuts"
        when: !updateIsBlocked
        restoreMode: Binding.RestoreNone
        value: {
            var stealer = AppletLayouts.findItem(layouts, appletItem => appletItem.index>=0
                                                 && appletItem.communicator
                                                 && appletItem.communicator.positionShortcutsAreSupported
                                                 && appletItem.communicator.bridge.shortcuts.client.isStealingGlobalPositionShortcuts);

            return stealer ? stealer.index : -1;
        }
    }
}
