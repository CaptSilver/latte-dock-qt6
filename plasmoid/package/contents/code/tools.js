/*
    SPDX-FileCopyrightText: 2016 Smith AR <audoban@openmailbox.org>
    SPDX-FileCopyrightText: 2016-2018 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

function insertIndexAt(above, x, y) {
    if (above && above.itemIndex) {
        return above.itemIndex;
    } else {
        var distance = root.vertical ? y : x;
        var step = appletAbilities.metrics.totals.length;
        var stripe = Math.ceil(distance / step);

        return stripe-1;
    }
}

// Names of the desktops a task is on, in the task's order. Desktop ids are opaque
// (strings on Wayland), so they are matched against desktopIds, never used as indexes.
// Ids that are not in desktopIds are left out.
function desktopNamesForIds(ids, desktopIds, desktopNames) {
    var names = [];

    if (!ids || !desktopIds || !desktopNames) {
        return names;
    }

    for (var i = 0; i < ids.length; ++i) {
        var pos = desktopIds.indexOf(ids[i]);

        if (pos >= 0 && pos < desktopNames.length) {
            names.push(desktopNames[pos]);
        }
    }

    return names;
}
