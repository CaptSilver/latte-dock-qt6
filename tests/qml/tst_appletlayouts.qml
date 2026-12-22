/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The shared walk over the start, main and end layouts of the containment. The helper
// only needs objects exposing startLayout/mainLayout/endLayout with a `children` list,
// so plain JS objects stand in for the layouts.

import QtQuick
import QtTest
import "../../containment/package/contents/code/AppletLayouts.js" as AppletLayouts

TestCase {
    id: testCase
    name: "AppletLayouts"

    function layoutsOf(start, main, end) {
        return {
            startLayout: {children: start},
            mainLayout: {children: main},
            endLayout: {children: end}
        };
    }

    function test_forEachItemVisitsStartThenMainThenEnd() {
        const seen = [];
        AppletLayouts.forEachItem(layoutsOf([{id: "s1"}, {id: "s2"}], [{id: "m1"}], [{id: "e1"}]),
                                  item => seen.push(item.id));
        compare(seen, ["s1", "s2", "m1", "e1"]);
    }

    function test_forEachItemSkipsEmptyEntries() {
        const seen = [];
        AppletLayouts.forEachItem(layoutsOf([null, {id: "s1"}], [undefined, {id: "m1"}], [{id: "e1"}, null]),
                                  item => seen.push(item.id));
        compare(seen, ["s1", "m1", "e1"]);
    }

    function test_forEachItemOverEmptyLayoutsNeverVisits() {
        let calls = 0;
        AppletLayouts.forEachItem(layoutsOf([], [], []), () => { ++calls; });
        compare(calls, 0);
    }

    function test_findItemPrefersTheStartMatch() {
        const start = {id: "s", hit: true};
        const found = AppletLayouts.findItem(layoutsOf([{id: "s0"}, start], [{id: "m", hit: true}], [{id: "e", hit: true}]),
                                             item => item.hit);
        compare(found, start);
    }

    function test_findItemPrefersMainOverEnd() {
        const main = {id: "m", hit: true};
        const found = AppletLayouts.findItem(layoutsOf([{id: "s"}], [main], [{id: "e", hit: true}]),
                                             item => item.hit);
        compare(found, main);
    }

    function test_findItemStopsAtTheFirstMatch() {
        let calls = 0;
        AppletLayouts.findItem(layoutsOf([{id: 1}, {id: 2}, {id: 3}], [{id: 4}], [{id: 5}]),
                               item => { ++calls; return item.id === 2; });
        compare(calls, 2, "the predicate is not called past the match");
    }

    function test_findItemSkipsEmptyEntriesWithoutCallingThePredicate() {
        let calls = 0;
        const found = AppletLayouts.findItem(layoutsOf([null, undefined], [{id: "m"}], []),
                                             item => { ++calls; return true; });
        compare(found.id, "m");
        compare(calls, 1);
    }

    function test_findItemReturnsNullWithoutAMatch() {
        compare(AppletLayouts.findItem(layoutsOf([{id: 1}], [{id: 2}], [{id: 3}]), () => false), null);
        compare(AppletLayouts.findItem(layoutsOf([], [], []), () => true), null);
    }
}
