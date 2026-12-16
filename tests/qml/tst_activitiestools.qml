/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Characterization tests for the helpers activitiesTools.js keeps.
//
// main.qml calls importLaunchersToNewArchitecture() once at startup to move the
// old semicolon-separated "launchers" config string into "launchers59".
// restoreLaunchers() and get() do the parsing for it; getIndex() is what
// main.qml's launcherExists() calls.
//
// activitiesTools.js is not a .pragma library: every importer gets its own copy of
// the module variables, and main.qml fills them in before calling the import. The
// tests do the same. "plasmoid" is a plain module variable, not the attached
// Plasmoid object, so a QtObject carrying the two configuration keys is an honest
// stand-in for what main.qml hands over.

import QtQuick
import QtTest
import "../../plasmoid/package/contents/code/activitiesTools.js" as ActivitiesTools

TestCase {
    id: root
    name: "ActivitiesTools"

    readonly property string nullActivity: "00000000-0000-0000-0000-000000000000"
    // marker; all-activities record with two launchers; activity record with one
    readonly property string legacyString:
        "multi;*;2;applications:a.desktop;applications:b.desktop;act-1;1;applications:c.desktop"

    QtObject {
        id: fakePlasmoid
        readonly property QtObject configuration: QtObject {
            property string launchers: ""
            property var launchers59: []
        }
    }

    function init() {
        fakePlasmoid.configuration.launchers = "";
        fakePlasmoid.configuration.launchers59 = [];
        ActivitiesTools.plasmoid = fakePlasmoid;
        ActivitiesTools.launchersOnActivities = [];
        ActivitiesTools.currentActivity = "act-1";

        // the module variables must really be the ones the functions read;
        // otherwise every case below would pin an empty result
        verify(ActivitiesTools.plasmoid === fakePlasmoid);
        compare(ActivitiesTools.currentActivity, "act-1");
    }

    function test_importRewritesLegacyStringIntoLaunchers59() {
        fakePlasmoid.configuration.launchers = legacyString;
        ActivitiesTools.importLaunchersToNewArchitecture();
        compare(fakePlasmoid.configuration.launchers59,
                ["[act-1]\napplications:c.desktop", "applications:a.desktop", "applications:b.desktop"]);
        compare(fakePlasmoid.configuration.launchers, "");
    }

    function test_importSkipsWhenLaunchers59AlreadySet() {
        fakePlasmoid.configuration.launchers59 = ["applications:x.desktop"];
        fakePlasmoid.configuration.launchers = legacyString;
        ActivitiesTools.importLaunchersToNewArchitecture();
        compare(fakePlasmoid.configuration.launchers59, ["applications:x.desktop"]);
        compare(fakePlasmoid.configuration.launchers, legacyString);
    }

    function test_importSkipsWhenNoLegacyString() {
        ActivitiesTools.importLaunchersToNewArchitecture();
        compare(fakePlasmoid.configuration.launchers59.length, 0);
        // restoreLaunchers was not reached
        compare(ActivitiesTools.launchersOnActivities.length, 0);
    }

    // Pins a quirk rather than endorsing it: while the current activity is still the
    // null UUID the parse is skipped, yet the import goes on to write an empty
    // launchers59 and clear the old string.
    function test_importDropsLegacyStringWhileActivityIsNull() {
        ActivitiesTools.currentActivity = nullActivity;
        fakePlasmoid.configuration.launchers = legacyString;
        ActivitiesTools.importLaunchersToNewArchitecture();
        compare(fakePlasmoid.configuration.launchers59.length, 0);
        compare(fakePlasmoid.configuration.launchers, "");
    }

    function test_restoreReturnsAllActivitiesThenCurrent() {
        fakePlasmoid.configuration.launchers = legacyString;
        compare(ActivitiesTools.restoreLaunchers(),
                ["applications:a.desktop", "applications:b.desktop", "applications:c.desktop"]);
        compare(ActivitiesTools.launchersOnActivities.length, 2);
        compare(ActivitiesTools.get("*").launchers, ["applications:a.desktop", "applications:b.desktop"]);
        compare(ActivitiesTools.get("act-1").launchers, ["applications:c.desktop"]);
    }

    function test_restoreOmitsOtherActivitiesFromTheReturn() {
        ActivitiesTools.currentActivity = "act-2";
        fakePlasmoid.configuration.launchers = legacyString;
        compare(ActivitiesTools.restoreLaunchers(),
                ["applications:a.desktop", "applications:b.desktop"]);
        compare(ActivitiesTools.get("act-1").launchers, ["applications:c.desktop"]);
    }

    function test_restoreIgnoresAStringWithoutTheMultiMarker() {
        fakePlasmoid.configuration.launchers = "applications:a.desktop;applications:b.desktop";
        compare(ActivitiesTools.restoreLaunchers(), []);
        compare(ActivitiesTools.launchersOnActivities.length, 1);
        compare(ActivitiesTools.launchersOnActivities[0].id, "*");
        compare(ActivitiesTools.launchersOnActivities[0].launchers, []);
    }

    function test_restoreWithoutPlasmoidReturnsEmpty() {
        ActivitiesTools.plasmoid = null;
        compare(ActivitiesTools.restoreLaunchers(), []);
        compare(ActivitiesTools.launchersOnActivities.length, 0);
    }

    function test_getFindsRecordById() {
        ActivitiesTools.launchersOnActivities = [{id: "*", launchers: ["a"]}, {id: "act-1", launchers: []}];
        compare(ActivitiesTools.get("act-1").id, "act-1");
        compare(ActivitiesTools.get("missing"), undefined);
    }

    function test_getIndex() {
        compare(ActivitiesTools.getIndex("b", ["a", "b"]), 1);
        compare(ActivitiesTools.getIndex("z", ["a", "b"]), -1);
        compare(ActivitiesTools.getIndex("a", null), -1);
        compare(ActivitiesTools.getIndex("a", undefined), -1);
    }
}
