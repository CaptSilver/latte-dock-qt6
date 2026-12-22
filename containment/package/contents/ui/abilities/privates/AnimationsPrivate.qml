/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.7
import org.kde.plasma.plasmoid 2.0

import org.kde.latte.abilities.host 0.1 as AbilityHost

import "../../../code/AppletLayouts.js" as AppletLayouts

AbilityHost.Animations {
    id: animationsPrivate
    property Item layouts: null

    property bool updateIsBlocked: false

    Binding{
        target: animationsPrivate.requirements
        property: "zoomFactor"
        when: !updateIsBlocked
        restoreMode: Binding.RestoreNone
        value: {
            var zoom = 1.0;

            AppletLayouts.forEachItem(layouts, appletItem => {
                if (appletItem.index>=0
                        && appletItem.communicator
                        && appletItem.communicator.animationsAreSupported) {
                    zoom = Math.max(zoom, appletItem.communicator.bridge.animations.client.requirements.zoomFactor);
                }
            });

            return zoom;
        }
    }

}
