/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Drives the plasmoid's MediaPlayers helper (the only file that knows the
// org.kde.plasma.private.mpris module) without constructing the real
// Mpris2Model: that model talks to the session bus on construction and the
// pkg suite runs with a dead bus. The helper takes an injected model instead.
//
// The test file still imports the real module, so the enum values asserted
// below come from it and a rename upstream fails here. What this cannot pin is
// the method name `playerForLauncherUrl` on the real model; only a live run
// with a real player does.
import QtQuick
import QtTest
import org.kde.plasma.private.mpris as Mpris
import Stage 1.0

TestCase {
    id: root
    name: "MediaPlayers"
    when: windowShown

    readonly property url targetUrl: Stage.share("plasma/plasmoids/org.kde.latte.plasmoid/contents/ui/MediaPlayers.qml")

    property var modelCalls: []
    property var modelAnswer: null

    // Stand-in for Mpris2Model: records the arguments, answers with modelAnswer.
    QtObject {
        id: fakeModel
        signal rowsInserted()
        signal rowsRemoved()
        signal modelReset()
        function playerForLauncherUrl(url, pid) {
            root.modelCalls.push([url, pid]);
            return root.modelAnswer;
        }
    }

    ListModel { id: watched }

    function init() {
        modelCalls = [];
        modelAnswer = null;
        watched.clear();
    }

    function make() {
        const c = Qt.createComponent(targetUrl);
        verify(c.status === Component.Ready, "compile failed: " + c.errorString());
        const obj = createTemporaryObject(c, root, { createModel: false });
        verify(obj, "instantiation failed");
        return obj;
    }

    function recorder() {
        const calls = [];
        const p = {
            Play: function() { calls.push("Play"); },
            Pause: function() { calls.push("Pause"); },
            PlayPause: function() { calls.push("PlayPause"); },
            Next: function() { calls.push("Next"); },
            Previous: function() { calls.push("Previous"); },
            Stop: function() { calls.push("Stop"); },
            Quit: function() { calls.push("Quit"); },
            Raise: function() { calls.push("Raise"); }
        };
        return { player: p, calls: calls };
    }

    function test_noModelIsCreatedWhenDisabled() {
        const obj = make();
        compare(obj.model, null);
    }

    function test_playerFor_emptyUrlIsNullAndSkipsModel() {
        const obj = make();
        obj.model = fakeModel;
        modelAnswer = { id: "p" };
        compare(obj.playerFor("", 5), null);
        compare(obj.playerFor(undefined, 5), null);
        compare(modelCalls.length, 0);
    }

    function test_playerFor_clampsNegativePid() {
        const obj = make();
        obj.model = fakeModel;
        modelAnswer = { id: "p" };
        compare(obj.playerFor("applications:x.desktop", -1), modelAnswer);
        compare(modelCalls.length, 1);
        compare(modelCalls[0][1], 0);
        obj.playerFor("applications:x.desktop", 42);
        compare(modelCalls[1][1], 42);
    }

    function test_playerFor_withoutModelIsNull() {
        const obj = make();
        compare(obj.playerFor("applications:x.desktop", 1), null);
    }

    function test_isPlaying() {
        const obj = make();
        compare(obj.isPlaying(null), false);
        compare(obj.isPlaying({ playbackStatus: Mpris.PlaybackStatus.Playing }), true);
        compare(obj.isPlaying({ playbackStatus: Mpris.PlaybackStatus.Paused }), false);
        compare(obj.isPlaying({ playbackStatus: Mpris.PlaybackStatus.Stopped }), false);
        compare(obj.isPlaying({ playbackStatus: "Playing" }), false, "the old string status must not count");
    }

    function test_forwarders_callTheMatchingVerb() {
        const obj = make();
        const cases = [["play", "Play"], ["pause", "Pause"], ["playPause", "PlayPause"],
                       ["goNext", "Next"], ["goPrevious", "Previous"], ["stop", "Stop"],
                       ["quit", "Quit"], ["raise", "Raise"]];
        for (var i = 0; i < cases.length; ++i) {
            const r = recorder();
            obj[cases[i][0]](r.player);
            compare(r.calls.length, 1, cases[i][0]);
            compare(r.calls[0], cases[i][1], cases[i][0]);
        }
    }

    function test_forwarders_ignoreNullPlayer() {
        const obj = make();
        const names = ["play", "pause", "playPause", "goNext", "goPrevious", "stop", "quit", "raise"];
        for (var i = 0; i < names.length; ++i) {
            obj[names[i]](null);
        }
        verify(true);
    }

    function test_revision_followsWatchedModelRowChanges() {
        const obj = make();
        obj.watchedModel = watched;
        const before = obj.revision;
        watched.append({ name: "a" });
        compare(obj.revision, before + 1, "rowsInserted");
        watched.remove(0);
        compare(obj.revision, before + 2, "rowsRemoved");
    }

    function test_playerFor_bindingReevaluatesWhenPlayersComeAndGo() {
        const obj = make();
        obj.model = fakeModel;
        obj.watchedModel = watched;
        const probe = Qt.createQmlObject('import QtQuick\nQtObject { property var src; property var counter: ({n: 0}); property var value: { counter.n++; return src ? src.playerFor("applications:x.desktop", 0) : null; } }', root, "probe");
        probe.src = obj;
        const start = probe.counter.n;
        watched.append({ name: "a" });
        verify(probe.counter.n > start, "binding must re-run on insert");
        const mid = probe.counter.n;
        watched.remove(0);
        verify(probe.counter.n > mid, "binding must re-run on remove");
        probe.destroy();
    }

    function test_revision_followsTheModelThroughTheProductionBinding() {
        const obj = make();
        obj.model = fakeModel;
        const before = obj.revision;
        fakeModel.rowsInserted();
        compare(obj.revision, before + 1, "rowsInserted");
        fakeModel.rowsRemoved();
        compare(obj.revision, before + 2, "rowsRemoved");
        fakeModel.modelReset();
        compare(obj.revision, before + 3, "modelReset");
    }
}
