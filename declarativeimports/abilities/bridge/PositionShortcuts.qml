/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.0

BridgeItem {
    id: shortcutsBridge
    readonly property bool isConnected: host && client

    // The target exists only while both ends do, so a peer that is cleared, replaced or
    // destroyed stops being forwarded to without anyone having to disconnect it.
    Connections {
        target: shortcutsBridge.isConnected ? shortcutsBridge.host : null
        function onSglActivateEntryAtIndex(entryIndex) {
            shortcutsBridge.client.sglActivateEntryAtIndex(entryIndex);
        }
        function onSglNewInstanceForEntryAtIndex(entryIndex) {
            shortcutsBridge.client.sglNewInstanceForEntryAtIndex(entryIndex);
        }
    }

    onClientChanged: {
        if (client) {
            if (host.appletIdStealingPositionShortcuts !== shortcutsBridge.appletIndex) {
                client.disabledIsStealingGlobalPositionShortcuts();
            }
        }
    }
    Connections {
        target: client
        onIsStealingGlobalPositionShortcutsChanged: {
            if (isConnected && client.isStealingGlobalPositionShortcuts) {
                host.currentAppletStealingPositionShortcuts(appletIndex);
            }
        }
    }

    Connections {
        target: host
        function onCurrentAppletStealingPositionShortcuts(id) {
            if (appletIndex !== id && client) {
                client.disabledIsStealingGlobalPositionShortcuts();
            }
        }
    }
}
