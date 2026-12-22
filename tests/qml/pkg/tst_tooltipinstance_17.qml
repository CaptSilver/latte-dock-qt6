/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Headless coverage driver for previews/ToolTipInstance.qml.
//
// The delegate reads a pile of enclosing-scope ids (isGroup, isWin, root,
// mpris2Source, tasksModel, parentTask, windowsPreviewDlg, backend,
// toolTipDelegate, virtualDesktopInfo, activityInfo, ...) that only exist
// inside a live dock. Rather than swallow the ReferenceErrors those throw, we
// load the staged/instrumented copy through a Loader living in a wrapper that
// *declares* every ambient name as a property/QtObject with the real shape.
// Loader-created items inherit the wrapper's QML context, so the delegate's
// unqualified lookups resolve to our mocks and each function/handler runs
// end-to-end with assertable return values and side effects.
import QtQuick
import QtTest
import Stage 1.0

TestCase {
    id: tc
    name: "ToolTipInstance17"
    when: windowShown

    readonly property url target: Stage.share("plasma/plasmoids/org.kde.latte.plasmoid/contents/ui/previews/ToolTipInstance.qml")

    // Fresh wrapper per test: declares every ambient name ToolTipInstance reads.
    // Recording objects (backend/tasksModel/windowsPreviewDlg/mpris2Source) let
    // the onClicked handlers assert observable side effects. The staged delegate
    // loads through vLoader and inherits this context.
    function makeWrapper(props) {
        const wrapperSrc =
            'import QtQuick\n'
          + 'Item {\n'
          + '  id: host\n'
          // --- recording sinks the handlers write to ---
          + '  property var closeRequests: []\n'
          + '  property var activateRequests: []\n'
          + '  property int cancelHighlightCalls: 0\n'
          + '  property var mprisCalls: []\n'
          // --- plain ambient values the delegate reads ---
          + '  property bool isGroup: false\n'
          + '  property bool isWin: false\n'
          + '  property string icon: "application-x-executable"\n'
          + '  property string appName: "Firefox"\n'
          + '  property var genericName: "Web Browser"\n'
          + '  property string displayParent: "Some Page - Firefox"\n'
          + '  property int pidParent: 111\n'
          + '  property bool hideCloseButtons: false\n'
          + '  property real textWidth: 200\n'
          + '  property var windows: []\n'
          + '  property var parentTask: null\n'
          + '  property var virtualDesktopParent: []\n'
          + '  property var isOnAllVirtualDesktopsParent: false\n'
          + '  property var activitiesParent\n'   // intentionally undefined by default
          + '  property var model\n'               // delegate model context; group title reads model.display
          // --- i18nc shim (no live translation engine headless) ---
          + '  function i18nc(ctx, fmt, a1) {\n'
          + '     if (a1 === undefined) return fmt;\n'
          + '     return fmt.replace("%1", a1);\n'
          + '  }\n'
          // --- root: the plasmoid root the delegate dots into ---
          + '  property QtObject root: QtObject {\n'
          + '     property bool showOnlyCurrentDesktop: false\n'
          + '     property bool showOnlyCurrentActivity: false\n'
          + '     function createContextMenu(t, i) { return null; }\n'
          + '     function forcePreviewsHiding(x) {}\n'
          + '     function windowsHovered(ids, h) {}\n'
          + '  }\n'
          // --- mainToolTip ---
          + '  property QtObject mainToolTip: QtObject { property bool isMinimizedParent: false }\n'
          // --- toolTipDelegate ---
          + '  property QtObject toolTipDelegate: QtObject { property string launcherUrl: "applications:firefox.desktop" }\n'
          // --- windowsPreviewDlg (handler flips .visible) ---
          + '  property QtObject windowsPreviewDlg: QtObject { property bool visible: true }\n'
          // --- backend (handler calls cancelHighlightWindows) ---
          + '  property QtObject backend: QtObject {\n'
          + '     function cancelHighlightWindows() { host.cancelHighlightCalls += 1; }\n'
          + '  }\n'
          // --- tasksModel (handlers call requestClose/requestActivate) ---
          + '  property QtObject tasksModel: QtObject {\n'
          + '     function requestClose(idx) { host.closeRequests.push(idx); }\n'
          + '     function requestActivate(idx) { host.activateRequests.push(idx); }\n'
          + '  }\n'
          // --- mpris2Source: player lookup + lower-case control forwarders ---
          + '  property QtObject mprisPlayer: null\n'
          + '  property QtObject mpris2Source: QtObject {\n'
          + '     function playerFor(url, pid) { return host.mprisPlayer; }\n'
          + '     function isPlaying(p) { return !!p && p.playbackStatus === "Playing"; }\n'
          + '     function play(p) { host.mprisCalls.push(["play", p]); }\n'
          + '     function pause(p) { host.mprisCalls.push(["pause", p]); }\n'
          + '     function goNext(p) { host.mprisCalls.push(["goNext", p]); }\n'
          + '     function goPrevious(p) { host.mprisCalls.push(["goPrevious", p]); }\n'
          + '     function raise(p) { host.mprisCalls.push(["raise", p]); }\n'
          + '  }\n'
          // --- appletAbilities.myView.screenGeometry (thumbnail height ratio) ---
          + '  property QtObject appletAbilities: QtObject {\n'
          + '     property QtObject myView: QtObject {\n'
          + '        property rect screenGeometry: Qt.rect(0, 0, 1920, 1080)\n'
          + '     }\n'
          + '  }\n'
          // --- virtualDesktopInfo / activityInfo for generateSubText ---
          + '  property QtObject virtualDesktopInfo: QtObject {\n'
          + '     property var desktopNames: ["Desktop 1", "Desktop 2"]\n'
          + '     property var desktopIds: ["uuid-a", "uuid-b"]\n'
          + '     property int numberOfDesktops: 2\n'
          + '  }\n'
          + '  property string curActivity: "act-current"\n'
          + '  property QtObject activityInfo: QtObject {\n'
          + '     property int numberOfRunningActivities: 2\n'
          + '     property string currentActivity: host.curActivity\n'
          + '     function activityName(id) { return id === "act-current" ? "Current" : ("Name:" + id); }\n'
          + '  }\n'
          + '  property Loader vLoader: Loader { source: host.vSource }\n'
          + '  property url vSource\n'
          + '}\n';
        const w = Qt.createQmlObject(wrapperSrc, tc, "tooltipWrapper");
        verify(w, "wrapper create failed");
        if (props !== undefined) {
            for (var k in props) {
                w[k] = props[k];
            }
        }
        // Set the source last so the delegate is created with the mocks wired.
        w.vSource = target;
        return w;
    }

    function instanceOf(w) {
        tryVerify(function() { return w.vLoader.status === Loader.Ready
                                   || w.vLoader.status === Loader.Error; }, 4000);
        verify(w.vLoader.status === Loader.Ready,
               "delegate load failed status=" + w.vLoader.status
               + " err=" + w.vLoader.sourceComponent);
        const item = w.vLoader.item;
        verify(item, "no loaded delegate item");
        return item;
    }

    // Walk an object tree, returning the first node whose id-ish objectName or
    // declared `id` matches; we instead match by a probe function the caller gives.
    function findFirst(node, matches) {
        var stack = [node];
        var guard = 0;
        while (stack.length > 0 && guard < 5000) {
            guard++;
            var n = stack.pop();
            if (!n)
                continue;
            if (matches(n))
                return n;
            var kids = n.children;
            if (kids !== undefined)
                for (var i = 0; i < kids.length; ++i)
                    stack.push(kids[i]);
            var res = n.resources;
            if (res !== undefined)
                for (var j = 0; j < res.length; ++j)
                    stack.push(res[j]);
        }
        return null;
    }

    // isTaskActive: isGroup branch returns own isActive; non-group branch reads
    // parentTask.isActive, or false when no parentTask.
    function test_isTaskActive() {
        // group case -> returns this.isActive
        const wg = makeWrapper({ isGroup: true });
        const mg = instanceOf(wg);
        mg.isActive = true;
        verify(mg.isTaskActive(), "group+active should be active");
        mg.isActive = false;
        verify(!mg.isTaskActive(), "group+inactive should be inactive");

        // non-group, no parentTask -> false
        const wn = makeWrapper({ isGroup: false, parentTask: null });
        const mn = instanceOf(wn);
        verify(!mn.isTaskActive(), "non-group without parentTask should be false");

        // non-group, parentTask present -> mirrors parentTask.isActive
        const pt = Qt.createQmlObject('import QtQuick; QtObject { property bool isActive: true }', tc, "parentTaskMock");
        const wp = makeWrapper({ isGroup: false, parentTask: pt });
        const mp = instanceOf(wp);
        verify(mp.isTaskActive(), "non-group should mirror parentTask.isActive=true");
        pt.isActive = false;
        verify(!mp.isTaskActive(), "non-group should mirror parentTask.isActive=false");
    }

    // generateTitle: !isWin returns genericName (or "" when undefined).
    function test_generateTitle_notWindow() {
        const w = makeWrapper({ isWin: false, genericName: "Web Browser" });
        const m = instanceOf(w);
        compare(m.generateTitle(), "Web Browser");

        const w2 = makeWrapper({ isWin: false, genericName: undefined });
        const m2 = instanceOf(w2);
        compare(m2.generateTitle(), "");
    }

    // generateTitle: window, non-group -> uses displayParent and strips a
    // trailing appName plus the KWin "<n>" counter, re-appending the counter.
    function test_generateTitle_window_stripsAppNameAndCounter() {
        // "Some Page - Firefox" with appName "Firefox" -> drops " - Firefox"
        const w = makeWrapper({ isWin: true, isGroup: false,
                                appName: "Firefox",
                                displayParent: "Some Page - Firefox" });
        const m = instanceOf(w);
        compare(m.generateTitle(), "Some Page");

        // Title that is only the appName collapses to the em-dash placeholder.
        const w2 = makeWrapper({ isWin: true, isGroup: false,
                                 appName: "Firefox", displayParent: "Firefox" });
        const m2 = instanceOf(w2);
        compare(m2.generateTitle(), "—");

        // KWin counter "<2>" is saved and re-appended after appName stripping.
        const w3 = makeWrapper({ isWin: true, isGroup: false,
                                 appName: "Firefox",
                                 displayParent: "Some Page - Firefox <2>" });
        const m3 = instanceOf(w3);
        compare(m3.generateTitle(), "Some Page <2>");
    }

    // generateTitle: window + group -> reads ambient model.display; undefined
    // display -> "". The group branch reads `model` from the creation context,
    // so the mock lives on the wrapper.
    function test_generateTitle_group_fromModel() {
        const w = makeWrapper({ isWin: true, isGroup: true });
        w.model = { display: "Window Title - Firefox" };
        const m = instanceOf(w);
        compare(m.generateTitle(), "Window Title");

        const w2 = makeWrapper({ isWin: true, isGroup: true });
        w2.model = { display: undefined };
        const m2 = instanceOf(w2);
        compare(m2.generateTitle(), "");
    }

    // generateSubText: activitiesParent undefined returns "" immediately.
    function test_generateSubText_noActivitiesParent() {
        const w = makeWrapper({ isGroup: false });   // activitiesParent stays undefined
        const m = instanceOf(w);
        compare(m.generateSubText(), "");
    }

    // generateSubText: non-group with a desktop set on >1 desktops and an empty
    // activity list on >1 running activities -> both an "On ..." line and the
    // "Available on all activities" line. The desktop is looked up by id.
    function test_generateSubText_desktopAndAllActivities() {
        const w = makeWrapper({ isGroup: false,
                                virtualDesktopParent: ["uuid-a"],   // Desktop 1 by id
                                isOnAllVirtualDesktopsParent: false });
        // activitiesParent: empty array -> "all activities" branch (numberOfRunning>1)
        w.activitiesParent = [];
        const m = instanceOf(w);
        const txt = m.generateSubText();
        verify(txt.indexOf("Desktop 1") !== -1, "desktop name missing: " + txt);
        verify(txt.indexOf("all activities") !== -1, "all-activities line missing: " + txt);
    }

    // Desktop ids are opaque strings; the name comes from the matching desktopIds slot.
    function test_generateSubText_desktopNameFromStringId() {
        const w = makeWrapper({ isGroup: false,
                                virtualDesktopParent: ["uuid-b"],
                                isOnAllVirtualDesktopsParent: false,
                                activitiesParent: ["act-current"] });
        const m = instanceOf(w);
        compare(m.generateSubText(), "On Desktop 2");
    }

    function test_generateSubText_severalDesktops() {
        const w = makeWrapper({ isGroup: false,
                                virtualDesktopParent: ["uuid-b", "uuid-a"],
                                isOnAllVirtualDesktopsParent: false,
                                activitiesParent: ["act-current"] });
        const m = instanceOf(w);
        compare(m.generateSubText(), "On Desktop 2,Desktop 1");
    }

    // An id that resolves to no desktop leaves the line out instead of printing "On ".
    function test_generateSubText_unknownDesktopIdOmitsLine() {
        const w = makeWrapper({ isGroup: false,
                                virtualDesktopParent: ["gone"],
                                isOnAllVirtualDesktopsParent: false,
                                activitiesParent: ["act-current"] });
        compare(instanceOf(w).generateSubText(), "");

        // The [0] the task item binds when a window has no desktop list.
        const w2 = makeWrapper({ isGroup: false,
                                 virtualDesktopParent: [0],
                                 isOnAllVirtualDesktopsParent: false,
                                 activitiesParent: ["act-current"] });
        compare(instanceOf(w2).generateSubText(), "");
    }

    // A grouped task reads its desktops from the delegate model.
    function test_generateSubText_group_readsModelDesktops() {
        const w = makeWrapper({ isGroup: true,
                                activitiesParent: [],
                                model: { VirtualDesktops: ["uuid-b"], IsOnAllVirtualDesktops: false } });
        compare(instanceOf(w).generateSubText(), "On Desktop 2\nAvailable on all activities");

        const w2 = makeWrapper({ isGroup: true,
                                 activitiesParent: [],
                                 model: { VirtualDesktops: ["uuid-b"], IsOnAllVirtualDesktops: true } });
        compare(instanceOf(w2).generateSubText(), "Available on all activities");
    }

    // The thumbnail shadow is sized in logical pixels: item coordinates are already
    // device independent, so the size, the loader inset and the shadow offset are
    // plain numbers.
    function test_thumbnailShadow_usesLogicalSizes() {
        const w = makeWrapper({ isWin: true, isGroup: false });
        const m = instanceOf(w);

        const src = findFirst(m, function(n) { return n.shadowPx !== undefined; });
        verify(src, "thumbnail source item not found");
        compare(src.shadowPx, 8);

        const loader = findFirst(m, function(n) {
            return n.source !== undefined && String(n.source).indexOf("PipeWireThumbnail") !== -1;
        });
        verify(loader, "preview thumbnail loader not found");
        compare(loader.anchors.margins, 8);

        const sh = findFirst(m, function(n) { return n.shadowSizePx !== undefined; });
        verify(sh, "thumbnail ShadowedItem not found");
        compare(sh.shadowSizePx, 8);
        compare(sh.shadowVerticalOffset, 3);
        verify(sh.shadowBlur > 0, "shadow has no blur: " + sh.shadowBlur);
    }

    // generateSubText: non-group on a specific non-current activity ->
    // "Available on <name>" listing that activity.
    function test_generateSubText_specificActivity() {
        const w = makeWrapper({ isGroup: false,
                                virtualDesktopParent: [],
                                isOnAllVirtualDesktopsParent: false });
        w.activitiesParent = ["act-other"];   // not the current activity
        const m = instanceOf(w);
        const txt = m.generateSubText();
        verify(txt.indexOf("Name:act-other") !== -1,
               "activity name missing from subtext: " + txt);
    }

    // Close-button onClicked: non-group path hides windowsPreviewDlg, cancels
    // highlight, and requests close of submodelIndex.
    function test_closeButton_onClicked() {
        const w = makeWrapper({ isWin: true, isGroup: false });
        const m = instanceOf(w);
        m.submodelIndex = "idx-7";

        const btn = findFirst(m, function(n) {
            return n.objectName === "" && typeof n.clicked === "function"
                   && n.hasOwnProperty("icon") && String(n.icon ? n.icon.name : "") === "window-close";
        });
        verify(btn, "close button not found in delegate tree");

        btn.clicked();

        compare(w.windowsPreviewDlg.visible, false, "previews dlg not hidden");
        compare(w.cancelHighlightCalls, 1, "cancelHighlightWindows not called");
        compare(w.closeRequests.length, 1, "requestClose not called");
        compare(w.closeRequests[0], "idx-7", "requestClose got wrong index");
    }

    // Close-button onClicked, group path: skips windowsPreviewDlg hiding but
    // still cancels highlight + requests close.
    function test_closeButton_onClicked_group() {
        const w = makeWrapper({ isWin: true, isGroup: true });
        const m = instanceOf(w);
        m.submodelIndex = "grp-idx";

        const btn = findFirst(m, function(n) {
            return typeof n.clicked === "function"
                   && n.hasOwnProperty("icon") && String(n.icon ? n.icon.name : "") === "window-close";
        });
        verify(btn, "close button not found");

        w.windowsPreviewDlg.visible = true;
        btn.clicked();

        // group branch must not touch the previews dialog visibility
        compare(w.windowsPreviewDlg.visible, true, "group path should not hide previews dlg");
        compare(w.cancelHighlightCalls, 1, "cancelHighlightWindows not called");
        compare(w.closeRequests[0], "grp-idx");
    }

    // Stand-in for a PlayerContainer: notifying lower-case properties only
    // (Qt rejects upper-case method names in compiled QML, so the verbs live on
    // the mpris2Source stand-in).
    function makePlayer(status) {
        return Qt.createQmlObject(
            'import QtQuick\n'
          + 'QtObject {\n'
          + '  property string playbackStatus: "' + status + '"\n'
          + '  property bool canControl: true\n'
          + '  property bool canPlay: true\n'
          + '  property bool canPause: true\n'
          + '  property bool canGoPrevious: true\n'
          + '  property bool canGoNext: true\n'
          + '  property bool canRaise: true\n'
          + '  property string track: "Song"\n'
          + '  property string artist: "Band"\n'
          + '  property string artUrl: "file:///cover.png"\n'
          + '}\n', tc, "mprisPlayer");
    }

    function findPlayButton(m) {
        return findFirstWait(m, function(n) {
            return typeof n.clicked === "function"
                   && n.hasOwnProperty("icon")
                   && String(n.icon ? n.icon.name : "").indexOf("media-playback") !== -1;
        });
    }

    function findIconButton(m, iconName) {
        return findFirstWait(m, function(n) {
            return typeof n.clicked === "function"
                   && n.hasOwnProperty("icon")
                   && String(n.icon ? n.icon.name : "") === iconName;
        });
    }

    // mpris play-button onClicked: with a live player the playbackLoader builds
    // playerControlsComp; clicking the play/pause button asks mpris2Source to
    // play that player.
    function test_mprisPlayButton_onClicked() {
        const w = makeWrapper({ isWin: true, isGroup: true });
        const player = makePlayer("Paused");
        w.mprisPlayer = player;
        const m = instanceOf(w);
        verify(m.hasPlayer, "hasPlayer should be true with a player");
        verify(!m.playing, "should not be playing (status Paused)");

        const playBtn = findPlayButton(m);
        verify(playBtn, "play/pause button not found (playbackLoader inactive?)");

        playBtn.clicked();

        compare(w.mprisCalls.length, 1, "mpris control not invoked");
        compare(w.mprisCalls[0][0], "play", "not-playing click should call play()");
        compare(w.mprisCalls[0][1], player, "play() got the wrong player");
    }

    // mpris play-button onClicked, playing state -> pause() branch.
    function test_mprisPlayButton_pauseBranch() {
        const w = makeWrapper({ isWin: true, isGroup: true });
        const player = makePlayer("Playing");
        w.mprisPlayer = player;
        const m = instanceOf(w);
        verify(m.playing, "should be playing (status Playing)");

        const playBtn = findPlayButton(m);
        verify(playBtn, "play/pause button not found");

        playBtn.clicked();
        compare(w.mprisCalls[0][0], "pause", "playing click should call pause()");
        compare(w.mprisCalls[0][1], player);
    }

    function test_mprisSkipButtons_callPreviousAndNext() {
        const w = makeWrapper({ isWin: true, isGroup: true });
        const player = makePlayer("Paused");
        w.mprisPlayer = player;
        const m = instanceOf(w);

        const back = findIconButton(m, "media-skip-backward");
        const next = findIconButton(m, "media-skip-forward");
        back.clicked();
        next.clicked();

        compare(w.mprisCalls.length, 2);
        compare(w.mprisCalls[0][0], "goPrevious");
        compare(w.mprisCalls[0][1], player);
        compare(w.mprisCalls[1][0], "goNext");
        compare(w.mprisCalls[1][1], player);
    }

    function test_mprisSkipButtons_followPlayerCapabilities() {
        const w = makeWrapper({ isWin: true, isGroup: true });
        const player = makePlayer("Paused");
        player.canGoPrevious = false;
        w.mprisPlayer = player;
        const m = instanceOf(w);

        const back = findIconButton(m, "media-skip-backward");
        const next = findIconButton(m, "media-skip-forward");
        compare(back.enabled, false, "previous must be disabled without canGoPrevious");
        compare(next.enabled, true);
        verify(!m.canGoBack);
        verify(m.canGoNext);

        player.canGoNext = false;
        compare(next.enabled, false, "next must follow canGoNext");
    }

    function test_mprisTrackArtistAlbumArt_comeFromPlayer() {
        const w = makeWrapper({ isWin: true, isGroup: true });
        w.mprisPlayer = makePlayer("Paused");
        const m = instanceOf(w);
        compare(m.track, "Song");
        compare(m.artist, "Band");
        compare(m.albumArt, "file:///cover.png");
    }

    function test_noPlayer_hasNoPlaybackControls() {
        failOnWarning(/mpris2Source|playerFor|playerData/);
        const w = makeWrapper({ isWin: true, isGroup: true });
        const m = instanceOf(w);
        compare(m.hasPlayer, false);
        compare(m.playing, false);
        compare(m.track, "");
        compare(m.artist, "");
        compare(m.albumArt, "");
        wait(50);
        compare(findFirst(m, function(n) {
            return typeof n.clicked === "function" && n.hasOwnProperty("icon")
                   && String(n.icon ? n.icon.name : "").indexOf("media-") === 0;
        }), null, "playback controls must not exist without a player");
    }

    // The mpris module is optional: without it the Loader in main.qml yields no
    // item and the delegate must still build without touching it.
    function test_missingMprisSource_hasNoPlayerAndDoesNotThrow() {
        failOnWarning(/mpris2Source|playerFor|playerData/);
        const w = makeWrapper({ isWin: true, isGroup: true, mpris2Source: null });
        const m = instanceOf(w);
        compare(m.hasPlayer, false);
        compare(m.playing, false);
        compare(m.canControl, false);
    }

    // Like findFirst but retries: the playerControls live in a Loader that builds
    // a frame after hasPlayer flips true.
    function findFirstWait(node, matches) {
        var found = null;
        tryVerify(function() {
            found = findFirst(node, matches);
            return found !== null;
        }, 4000, "node never appeared in tree");
        return found;
    }
}
