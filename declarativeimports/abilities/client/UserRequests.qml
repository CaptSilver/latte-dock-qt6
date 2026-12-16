/*
    SPDX-FileCopyrightText: 2020 Michail Vourlakos <mvourlakos@gmail.com>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick 2.0

import org.kde.latte.abilities.definition 0.1 as AbilityDefinition

AbilityDefinition.UserRequests {
    id: _userRequests
    property Item bridge: null
    readonly property bool isActive: bridge !== null

    // Follows whichever bridge is current, and whatever that bridge currently exposes as
    // its userRequests, including neither.
    Connections {
        target: _userRequests.bridge ? _userRequests.bridge.userRequests : null
        function onSglViewType(viewType) {
            _userRequests.sglViewType(viewType);
        }
    }
}
