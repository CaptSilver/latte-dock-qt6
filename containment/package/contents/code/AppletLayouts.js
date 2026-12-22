/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

.pragma library

//! The containment keeps its applets in three layouts, always read in the same order:
//! start, main, end. These helpers take that walk out of every ability that needs it.
//! They read nothing from the importing file, only from the `layouts` object passed in,
//! so a Binding that calls them still tracks the property reads made on the way.

function layoutAt(layouts, position) {
    if (position === 0) {
        return layouts.startLayout;
    } else if (position === 1) {
        return layouts.mainLayout;
    }

    return layouts.endLayout;
}

//! Calls visit(item) for every child of the start, main and end layouts, in that order.
//! Empty entries are skipped.
function forEachItem(layouts, visit) {
    for (var l=0; l<=2; ++l) {
        var grid = layoutAt(layouts, l);

        for (var i=0; i<grid.children.length; ++i) {
            var item = grid.children[i];

            if (item) {
                visit(item);
            }
        }
    }
}

//! Returns the first child, in start, main, end order, for which matches(item) is truthy,
//! or null when there is none. It stops at the match: when several applets qualify, the
//! one in the earlier layout wins.
function findItem(layouts, matches) {
    for (var l=0; l<=2; ++l) {
        var grid = layoutAt(layouts, l);

        for (var i=0; i<grid.children.length; ++i) {
            var item = grid.children[i];

            if (item && matches(item)) {
                return item;
            }
        }
    }

    return null;
}
