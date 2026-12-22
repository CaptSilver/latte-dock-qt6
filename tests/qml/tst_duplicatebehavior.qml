/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Qt 6 does not support two Behaviors on one property and warns about the second one. What
// happens anyway: the Behavior declared FIRST keeps the writes, whether or not it is enabled.
// An enabled Behavior followed by a disabled twin therefore still animates, and the twin is
// dead weight. These cases pin that on the three property shapes the duplicated pairs sat on:
// a built-in property, a QML-declared real, and a QML-declared color. The observable is
// whether a write is already at its target right after the assignment.

import QtQuick
import QtTest

TestCase {
    id: testCase
    name: "DuplicateBehavior"
    when: windowShown
    visible: true
    width: 100
    height: 100

    Component {
        id: pairedBuiltin
        Item {
            Behavior on opacity {
                enabled: true
                NumberAnimation { duration: 10000 }
            }
            Behavior on opacity {
                enabled: false
                NumberAnimation { duration: 0 }
            }
        }
    }

    Component {
        id: pairedReal
        Item {
            property real level: 0
            Behavior on level {
                enabled: true
                NumberAnimation { duration: 10000 }
            }
            Behavior on level {
                enabled: false
                NumberAnimation { duration: 0 }
            }
        }
    }

    Component {
        id: pairedColor
        Item {
            property color tint: "black"
            Behavior on tint {
                enabled: true
                ColorAnimation { duration: 10000 }
            }
            Behavior on tint {
                enabled: false
                ColorAnimation { duration: 0 }
            }
        }
    }

    Component {
        id: singleBuiltin
        Item {
            Behavior on opacity {
                enabled: true
                NumberAnimation { duration: 10000 }
            }
        }
    }

    Component {
        id: pairedReversed
        Item {
            Behavior on opacity {
                enabled: false
                NumberAnimation { duration: 0 }
            }
            Behavior on opacity {
                enabled: true
                NumberAnimation { duration: 10000 }
            }
        }
    }

    function test_singleBehaviorAnimates() {
        const item = createTemporaryObject(singleBuiltin, testCase, {opacity: 0});
        item.opacity = 1;
        verify(item.opacity < 1, "a lone enabled Behavior must still be animating");
    }

    function test_firstBehaviorOnABuiltinPropertyGoverns() {
        const item = createTemporaryObject(pairedBuiltin, testCase, {opacity: 0});
        item.opacity = 1;
        verify(item.opacity < 1, "the enabled first Behavior must animate despite the disabled twin");
    }

    function test_firstBehaviorOnARealPropertyGoverns() {
        const item = createTemporaryObject(pairedReal, testCase);
        item.level = 1;
        verify(item.level < 1, "the enabled first Behavior must animate despite the disabled twin");
    }

    function test_firstBehaviorOnAColorPropertyGoverns() {
        const item = createTemporaryObject(pairedColor, testCase);
        item.tint = "white";
        verify(item.tint.r < 1, "the enabled first Behavior must animate despite the disabled twin");
    }

    // The disabled twin declared first is the one consulted, so the property jumps.
    function test_disabledFirstBehaviorShadowsTheEnabledSecond() {
        const item = createTemporaryObject(pairedReversed, testCase, {opacity: 0});
        item.opacity = 1;
        compare(item.opacity, 1);
    }
}
