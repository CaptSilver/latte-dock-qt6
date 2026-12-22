/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Unit test for the tree walker the config-page tests share. The fixture is built so that
// each edge the walker follows is the only way to reach one of the named objects: a walker
// that drops an edge loses that object instead of finding it through another route. The one
// exception is contentChildren: on a QQC2 control or popup it is the content item's children,
// so contentItem.children always reaches the same objects and no fixture can isolate it.

import QtQuick
import QtQuick.Controls
import QtTest
import "shared/TreeWalk.js" as TreeWalk

TestCase {
    id: testCase
    name: "TreeWalk"
    width: 200
    height: 200
    visible: true
    when: windowShown

    Item {
        id: root
        objectName: "root"

        Item {
            objectName: "child"
            QtObject { objectName: "resource" }
        }

        Pane {
            id: pane
            objectName: "pane"
            Item { objectName: "paneItem" }
        }

        Loader {
            id: loader
            objectName: "loader"
            sourceComponent: Component { QtObject { objectName: "loadedObject" } }
        }

        Popup {
            id: popup
            objectName: "popup"
            Item { objectName: "popupItem" }
        }

        Popup {
            id: explicitPopup
            objectName: "explicitPopup"
            contentItem: Item { objectName: "explicitContent" }
        }

        Item {
            objectName: "first"
            Item { objectName: "firstInner" }
        }

        Item {
            objectName: "second"
            Item { objectName: "secondInner" }
        }
    }

    function names(list) {
        const out = [];
        for (let i = 0; i < list.length; ++i) {
            out.push(list[i].objectName);
        }
        return out;
    }

    function count(list, name) {
        return names(list).filter(function (n) { return n === name; }).length;
    }

    function byName(name) {
        return function (o) { return o.objectName === name; };
    }

    function test_fixtureKeepsEachEdgeAsTheOnlyPath() {
        const loaded = loader.item;
        verify(loaded, "the loader produced no object");
        compare(loaded.objectName, "loadedObject");
        compare(count(root.children, "loadedObject") + count(loader.children, "loadedObject"), 0,
                "the loaded object is also a child, so the item edge is not exercised");

        compare(popup.children, undefined, "a Popup has no children list to reach its content through");
        compare(count(root.children, "popupItem"), 0, "the popup content is also a child of the host");
        compare(popup.contentItem.children.length, 1);

        compare(explicitPopup.contentItem.objectName, "explicitContent");
        compare(count(explicitPopup.contentChildren, "explicitContent"), 0,
                "the explicit content item is also a content child, so the contentItem edge is not exercised");
    }

    function test_reachesEveryEdge() {
        const found = names(TreeWalk.all(root));
        for (const name of ["root", "child", "resource", "pane", "paneItem", "loader", "loadedObject", "popup", "popupItem", "explicitContent"]) {
            verify(found.indexOf(name) !== -1, name + " is not reachable");
        }
    }

    function test_visitsEachObjectOnce() {
        const found = TreeWalk.all(root);
        compare(count(found, "paneItem"), 1);
        compare(count(found, "popupItem"), 1);
        for (let i = 0; i < found.length; ++i) {
            compare(found.indexOf(found[i]), i, "an object was returned twice");
        }
    }

    function test_returnsDocumentOrder() {
        const found = names(TreeWalk.collect(root, function (o) {
            return o.objectName === "first" || o.objectName === "firstInner"
                || o.objectName === "second" || o.objectName === "secondInner";
        }));
        compare(found.join(","), "first,firstInner,second,secondInner");
    }

    function test_collectFilters() {
        const rootOnly = TreeWalk.collect(root, byName("root"));
        compare(rootOnly.length, 1);
        verify(rootOnly[0] === root, "the root must be offered to the predicate");

        const inner = names(TreeWalk.collect(root, function (o) { return o.objectName.indexOf("Inner") !== -1; }));
        compare(inner.join(","), "firstInner,secondInner");

        compare(TreeWalk.collect(root, byName("nothing like this")).length, 0);
    }

    function test_onlyRejectsAmbiguity() {
        verify(TreeWalk.only(root, byName("paneItem"), "paneItem") === TreeWalk.collect(root, byName("paneItem"))[0]);

        try {
            TreeWalk.only(root, byName("absent"), "absent thing");
            fail("only() accepted no match");
        } catch (e) {
            verify(("" + e).indexOf("absent thing: expected exactly one match, found 0") !== -1, "" + e);
        }

        try {
            TreeWalk.only(root, function (o) { return o.objectName.indexOf("Inner") !== -1; }, "inner items");
            fail("only() accepted two matches");
        } catch (e) {
            verify(("" + e).indexOf("inner items: expected exactly one match, found 2") !== -1, "" + e);
        }
    }

    function test_latteCheckBoxPredicate() {
        const complete = { clicked: function () {}, tooltip: "", value: 0, checked: false };
        verify(TreeWalk.isLatteCheckBox(complete));
        for (const missing of ["clicked", "tooltip", "value", "checked"]) {
            const partial = {};
            for (const key in complete) {
                if (key !== missing) {
                    partial[key] = complete[key];
                }
            }
            verify(!TreeWalk.isLatteCheckBox(partial), "accepted an object without " + missing);
        }
        verify(!TreeWalk.isLatteCheckBox({ clicked: 1, tooltip: "", value: 0, checked: false }),
               "clicked must be a function");
    }
}
