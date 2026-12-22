/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.0

// Adds the media-player entries to a task's context menu. It lives outside
// ContextMenu.qml because that file cannot be constructed headlessly.
// mpris2Source supplies isPlaying() and the verb forwarders.
QtObject {
    function addEntries(menu, player, mpris2Source, virtualDesktopsMenuItem, startNewInstanceItem, closeWindowItem, hasAudioStream) {
        var menuItem = menu.newMenuItem(menu);
        menuItem.text = i18nc("Play previous track", "Previous Track");
        menuItem.icon = "media-skip-backward";
        menuItem.enabled = Qt.binding(function() {
            return !!(player && player.canGoPrevious);
        });
        menuItem.clicked.connect(function() {
            mpris2Source.goPrevious(player);
        });
        menu.addMenuItem(menuItem, virtualDesktopsMenuItem);

        menuItem = menu.newMenuItem(menu);
        // PlasmaCore Menu doesn't actually handle icons or labels changing at runtime...
        menuItem.text = Qt.binding(function() {
            return mpris2Source.isPlaying(player) ? i18nc("Pause playback", "Pause") : i18nc("Start playback", "Play");
        });
        menuItem.icon = Qt.binding(function() {
            return mpris2Source.isPlaying(player) ? "media-playback-pause" : "media-playback-start";
        });
        menuItem.enabled = Qt.binding(function() {
            return !!(player && (mpris2Source.isPlaying(player) ? player.canPause : player.canPlay));
        });
        menuItem.clicked.connect(function() {
            mpris2Source.playPause(player);
        });
        menu.addMenuItem(menuItem, virtualDesktopsMenuItem);

        menuItem = menu.newMenuItem(menu);
        menuItem.text = i18nc("Play next track", "Next Track");
        menuItem.icon = "media-skip-forward";
        menuItem.enabled = Qt.binding(function() {
            return !!(player && player.canGoNext);
        });
        menuItem.clicked.connect(function() {
            mpris2Source.goNext(player);
        });
        menu.addMenuItem(menuItem, virtualDesktopsMenuItem);

        menuItem = menu.newMenuItem(menu);
        menuItem.text = i18nc("Stop playback", "Stop");
        menuItem.icon = "media-playback-stop";
        menuItem.clicked.connect(function() {
            mpris2Source.stop(player);
        });
        menu.addMenuItem(menuItem, virtualDesktopsMenuItem);

        // Technically media controls and audio streams are separate but for the user they're
        // semantically related, don't add a separator inbetween.
        if (!hasAudioStream) {
            menu.addMenuItem(menu.newSeparator(menu), virtualDesktopsMenuItem);
        }

        // If we don't have a window associated with the player but we can quit
        // it through MPRIS we'll offer a "Quit" option instead of "Close"
        if (!closeWindowItem.visible && player.canQuit) {
            menuItem = menu.newMenuItem(menu);
            menuItem.text = i18nc("Quit media player app", "Quit");
            menuItem.icon = "application-exit";
            menuItem.visible = Qt.binding(function() {
                return !closeWindowItem.visible;
            });
            menuItem.clicked.connect(function() {
                mpris2Source.quit(player);
            });
            menu.addMenuItem(menuItem);
        }

        // If we don't have a window associated with the player but we can raise
        // it through MPRIS we'll offer a "Restore" option
        if (!startNewInstanceItem.visible && player.canRaise) {
            menuItem = menu.newMenuItem(menu);
            menuItem.text = i18nc("Open or bring to the front window of media player app", "Restore");
            menuItem.icon = player.iconName;
            menuItem.visible = Qt.binding(function() {
                return !startNewInstanceItem.visible;
            });
            menuItem.clicked.connect(function() {
                mpris2Source.raise(player);
            });
            menu.addMenuItem(menuItem, startNewInstanceItem);
        }
    }
}
