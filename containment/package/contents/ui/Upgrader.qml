/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.1

import org.kde.plasma.plasmoid 2.0

Item{
    Component.onCompleted:  {
        v010_upgrade();
    }

    function v010_upgrade() {
        root.upgrader_v010_alignment();

        if (!Plasmoid.configuration.shadowsUpgraded) {
            if (Plasmoid.configuration.shadows > 0) {
                Plasmoid.configuration.appletShadowsEnabled = true;
            } else {
                Plasmoid.configuration.appletShadowsEnabled = false;
            }

            Plasmoid.configuration.shadowsUpgraded = true;
        }

        //! Latte 0.10 on Plasma 5 copies the containment's old Tasks settings over the first
        //! Tasks applet while this flag is false. Nothing here does that copy; mark it done so a
        //! layout taken back there keeps its applet settings.
        if (!Plasmoid.configuration.tasksUpgraded) {
            Plasmoid.configuration.tasksUpgraded = true;
        }
    }
}
