/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.2

import org.kde.plasma.private.mpris as Mpris

// The only file that knows the private mpris module. main.qml loads it through
// a Loader, so a distro that packages the module elsewhere loses the media
// controls and nothing else.
//
// Every PlayerContainer verb is called from here: the consumers go through the
// lower-case forwarders, which keeps the capitalised calls in the one file that
// is tested against the real module (Qt will not compile a stand-in method
// whose name starts with a capital).
QtObject {
    id: mediaPlayers

    // Tests turn the model creation off: Mpris2Model reaches for the session bus
    // as soon as it exists.
    property bool createModel: true
    property QtObject model: null
    property QtObject watchedModel: model

    // playerForLauncherUrl is a plain invokable with no change signal, so
    // bindings that call playerFor() depend on this counter to re-run when
    // players appear or go.
    property int revision: 0

    // A Connections cannot be a child of a QtObject, and the model has its own
    // slots called onRowsInserted/onRowsRemoved, so the handlers live in a
    // Connections made per model. Making it with its target already set avoids
    // the "no signal matches" warnings a null-target Connections prints.
    property QtObject watcher: null
    property Component watcherFactory: Component {
        Connections {
            function onRowsInserted() { mediaPlayers.revision++; }
            function onRowsRemoved() { mediaPlayers.revision++; }
            function onModelReset() { mediaPlayers.revision++; }
        }
    }

    onWatchedModelChanged: {
        if (watcher) {
            watcher.destroy();
        }
        watcher = watchedModel ? watcherFactory.createObject(mediaPlayers, { target: watchedModel }) : null;
    }

    property Component modelFactory: Component {
        Mpris.Mpris2Model {}
    }

    Component.onCompleted: {
        if (createModel && !model) {
            model = modelFactory.createObject(mediaPlayers);
        }
    }

    function playerFor(launcherUrl, pid) {
        // reading revision registers the dependency
        revision;

        if (!launcherUrl || launcherUrl === "" || !model) {
            return null;
        }

        // the model takes an unsigned pid; appPid is -1 when unknown
        return model.playerForLauncherUrl(launcherUrl, pid > 0 ? pid : 0);
    }

    function isPlaying(player) {
        return !!player && player.playbackStatus === Mpris.PlaybackStatus.Playing;
    }

    function play(player) { if (player) player.Play(); }
    function pause(player) { if (player) player.Pause(); }
    function playPause(player) { if (player) player.PlayPause(); }
    function goNext(player) { if (player) player.Next(); }
    function goPrevious(player) { if (player) player.Previous(); }
    function stop(player) { if (player) player.Stop(); }
    function quit(player) { if (player) player.Quit(); }
    function raise(player) { if (player) player.Raise(); }
}
