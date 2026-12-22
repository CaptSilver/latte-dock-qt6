/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Drives the helper that adds the media-player entries to a task's context
// menu. ContextMenu.qml itself cannot be constructed headlessly, so the block
// lives in its own object that takes the menu, the player, the mpris2Source
// forwarders and the anchor items as arguments; here each of them is a shaped
// stand-in that records what the helper does to it.
import QtQuick
import QtTest
import Stage 1.0

TestCase {
    id: root
    name: "ContextMenuMediaEntries"
    when: windowShown

    readonly property url targetUrl: Stage.share("plasma/plasmoids/org.kde.latte.plasmoid/contents/ui/ContextMenuMediaEntries.qml")

    // The helper calls i18nc unqualified; resolves against this creation context.
    function i18nc(ctx, msg) { return msg; }

    property var added: []
    property var separators: 0
    property var calls: []

    readonly property string itemSrc:
        'import QtQuick\n'
      + 'QtObject { property string text; property string icon; property bool enabled: true;\n'
      + '           property bool visible: true; property bool separator: false; signal clicked() }\n'

    QtObject {
        id: menu
        function newMenuItem(parent) { return Qt.createQmlObject(root.itemSrc, root, "item"); }
        function newSeparator(parent) {
            root.separators++;
            const s = Qt.createQmlObject(root.itemSrc, root, "sep");
            s.separator = true;
            return s;
        }
        function addMenuItem(item, before) { root.added.push({ item: item, before: before }); }
    }

    QtObject { id: desktopsAnchor }
    QtObject { id: newInstanceAnchor; property bool visible: true }
    QtObject { id: closeAnchor; property bool visible: true }

    QtObject {
        id: source
        // Read by isPlaying so a test can make the bindings that call it re-run.
        property int tick: 0
        function isPlaying(p) { tick; return !!p && p.playbackStatus === "Playing"; }
        function goPrevious(p) { root.calls.push(["goPrevious", p]); }
        function playPause(p) { root.calls.push(["playPause", p]); }
        function goNext(p) { root.calls.push(["goNext", p]); }
        function stop(p) { root.calls.push(["stop", p]); }
        function quit(p) { root.calls.push(["quit", p]); }
        function raise(p) { root.calls.push(["raise", p]); }
    }

    function makePlayer(props) {
        const p = Qt.createQmlObject(
            'import QtQuick\n'
          + 'QtObject { property string playbackStatus: "Paused"; property bool canControl: true;\n'
          + '  property bool canPlay: true; property bool canPause: true; property bool canGoPrevious: true;\n'
          + '  property bool canGoNext: true; property bool canQuit: false; property bool canRaise: false;\n'
          + '  property string iconName: "player-icon" }', root, "player");
        for (var k in props) {
            p[k] = props[k];
        }
        return p;
    }

    function init() {
        added = [];
        separators = 0;
        calls = [];
        closeAnchor.visible = true;
        newInstanceAnchor.visible = true;
    }

    function make() {
        const c = Qt.createComponent(targetUrl);
        verify(c.status === Component.Ready, "compile failed: " + c.errorString());
        const obj = createTemporaryObject(c, root, {});
        verify(obj, "instantiation failed");
        return obj;
    }

    function run(player, hasAudioStream) {
        make().addEntries(menu, player, source, desktopsAnchor, newInstanceAnchor, closeAnchor, hasAudioStream);
    }

    function test_transportEntriesInOrderBeforeDesktops() {
        const player = makePlayer({});
        run(player, true);
        compare(added.length, 4);
        const texts = added.map(a => a.item.text);
        compare(texts, ["Previous Track", "Play", "Next Track", "Stop"]);
        const icons = added.map(a => a.item.icon);
        compare(icons, ["media-skip-backward", "media-playback-start", "media-skip-forward", "media-playback-stop"]);
        for (var i = 0; i < added.length; ++i) {
            compare(added[i].before, desktopsAnchor);
        }
    }

    function test_clicksCallTheMatchingForwarder() {
        const player = makePlayer({});
        run(player, true);
        const verbs = ["goPrevious", "playPause", "goNext", "stop"];
        for (var i = 0; i < 4; ++i) {
            added[i].item.clicked();
            compare(calls.length, i + 1);
            compare(calls[i][0], verbs[i]);
            compare(calls[i][1], player);
        }
    }

    function test_playPauseEntryFollowsPlaybackStatus() {
        const player = makePlayer({ playbackStatus: "Paused", canPlay: true, canPause: false });
        run(player, true);
        const item = added[1].item;
        compare(item.text, "Play");
        compare(item.icon, "media-playback-start");
        compare(item.enabled, true);
        player.playbackStatus = "Playing";
        compare(item.text, "Pause");
        compare(item.icon, "media-playback-pause");
        compare(item.enabled, false, "playing follows canPause");
        player.canPause = true;
        compare(item.enabled, true);
    }

    function test_previousAndNextFollowCapabilities() {
        const player = makePlayer({ canGoPrevious: false, canGoNext: false });
        run(player, true);
        compare(added[0].item.enabled, false);
        compare(added[2].item.enabled, false);
        player.canGoPrevious = true;
        player.canGoNext = true;
        compare(added[0].item.enabled, true);
        compare(added[2].item.enabled, true);
    }

    function test_separatorOnlyWithoutAudioStream() {
        run(makePlayer({}), false);
        compare(separators, 1);
        compare(added.length, 5);
        compare(added[4].item.separator, true);
        compare(added[4].before, desktopsAnchor);
        init();
        run(makePlayer({}), true);
        compare(separators, 0);
    }

    function test_quitOnlyWithCanQuitAndHiddenCloseItem() {
        run(makePlayer({ canQuit: true }), true);
        compare(added.length, 4, "close item visible: no Quit");
        init();
        closeAnchor.visible = false;
        run(makePlayer({ canQuit: false }), true);
        compare(added.length, 4, "no canQuit: no Quit");
        init();
        closeAnchor.visible = false;
        const player = makePlayer({ canQuit: true });
        run(player, true);
        compare(added.length, 5);
        const q = added[4].item;
        compare(q.text, "Quit");
        compare(q.icon, "application-exit");
        compare(q.visible, true);
        closeAnchor.visible = true;
        compare(q.visible, false, "visibility follows the close item");
        q.clicked();
        compare(calls[0][0], "quit");
        compare(calls[0][1], player);
    }

    function test_restoreOnlyWithCanRaiseAndHiddenNewInstanceItem() {
        run(makePlayer({ canRaise: true }), true);
        compare(added.length, 4, "new-instance item visible: no Restore");
        init();
        newInstanceAnchor.visible = false;
        run(makePlayer({ canRaise: false }), true);
        compare(added.length, 4, "no canRaise: no Restore");
        init();
        newInstanceAnchor.visible = false;
        const player = makePlayer({ canRaise: true, iconName: "vlc" });
        run(player, true);
        compare(added.length, 5);
        const r = added[4].item;
        compare(r.text, "Restore");
        compare(r.icon, "vlc");
        compare(added[4].before, newInstanceAnchor);
        r.clicked();
        compare(calls[0][0], "raise");
        compare(calls[0][1], player);
    }

    function test_entriesStayQuietWhenThePlayerGoesAway() {
        failOnWarning(/canGo|canPlay|canPause|player/);
        // The binding closures hold the player in a JS variable, so they
        // outlive the object when the player quits with the menu open. A
        // destroyed object is not null in JS, its properties read undefined.
        const holder = { player: makePlayer({}) };
        run(holder.player, true);
        compare(added[0].item.enabled, true);
        holder.player.destroy();
        wait(50);
        // Destruction raises no change signal; re-run the play/pause bindings
        // the way a status change on the source would.
        source.tick++;
        compare(added[1].item.enabled, false);
    }
}
