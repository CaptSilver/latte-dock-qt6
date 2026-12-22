/*
    SPDX-FileCopyrightText: 2021 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.7

import "../../../code/AppletLayouts.js" as AppletLayouts

Item {
    id: _launchersprivate
    property Item layouts: null
    property bool updateIsBlocked: false

    readonly property bool hasStealingApplet: appletStealingDroppedLaunchers !== null

    property int appletIdStealingDroppedLaunchers: -1
    property Item appletStealingDroppedLaunchers: null

    signal currentAppletStealingDroppedLaunchers(int id);

    Binding {
        target: _launchersprivate
        property: "appletIdStealingDroppedLaunchers"
        when: !updateIsBlocked
        restoreMode: Binding.RestoreNone
        value: {
            var stealer = AppletLayouts.findItem(layouts, appletItem => appletItem.index>=0
                                                 && appletItem.communicator
                                                 && appletItem.communicator.launchersAreSupported
                                                 && appletItem.communicator.bridge.launchers.client.isStealingDroppedLaunchers);

            return stealer ? stealer.index : -1;
        }
    }


    Binding {
        target: _launchersprivate
        property: "appletStealingDroppedLaunchers"
        when: !updateIsBlocked
        restoreMode: Binding.RestoreNone
        value: {
            var stealer = AppletLayouts.findItem(layouts, appletItem => appletItem.index>=0
                                                 && appletItem.communicator
                                                 && appletItem.communicator.launchersAreSupported
                                                 && appletItem.communicator.bridge.launchers.client.isStealingDroppedLaunchers);

            return stealer ? stealer.communicator.bridge.launchers.client : null;
        }
    }
}
