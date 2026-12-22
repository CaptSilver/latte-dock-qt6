/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The one way the QML tests flatten an instantiated page to find a control in it.
//
// Edges followed from every node, in this order: children, resources, contentChildren,
// contentItem, item. The result is pre-order in that order, each list in index order, so
// "the first match" means the same thing in every test file.
//
// contentItem and item are followed because neither is reliably in `children`: a QQC2
// control's content and the object a Loader produced hang off those properties, and a
// control that is not an Item (a Popup) reaches its content only through them. An edge
// whose value is undefined or null is skipped, so non-Item objects are walked safely.
// Each object is visited once, which matters because contentChildren and
// contentItem.children name the same Items.
//
// Take a single control with only(), never with [0]: a match that appears earlier in the
// walk after an edge change would otherwise be driven silently in place of the intended one.

.pragma library

function collect(root, pred) {
    const found = [];
    const seen = [];
    visit(root, pred, found, seen);
    return found;
}

function visit(node, pred, found, seen) {
    if (node === undefined || node === null || seen.indexOf(node) !== -1) {
        return;
    }
    seen.push(node);
    if (pred(node)) {
        found.push(node);
    }
    visitList(node.children, pred, found, seen);
    visitList(node.resources, pred, found, seen);
    visitList(node.contentChildren, pred, found, seen);
    visit(node.contentItem, pred, found, seen);
    visit(node.item, pred, found, seen);
}

function visitList(list, pred, found, seen) {
    if (list === undefined || list === null) {
        return;
    }
    for (let i = 0; i < list.length; ++i) {
        visit(list[i], pred, found, seen);
    }
}

function all(root) {
    return collect(root, function () { return true; });
}

function only(root, pred, what) {
    const matches = collect(root, pred);
    if (matches.length !== 1) {
        throw new Error(what + ": expected exactly one match, found " + matches.length);
    }
    return matches[0];
}

// LatteComponents.CheckBox is a PlasmaComponents.CheckBox carrying the page-specific
// "value"/"tooltip" aliases and a "clicked" signal; those four members together name it.
function isLatteCheckBox(o) {
    return typeof o.clicked === "function"
        && typeof o.tooltip !== "undefined"
        && typeof o.value !== "undefined"
        && typeof o.checked !== "undefined";
}
