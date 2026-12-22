/*
    SPDX-FileCopyrightText: 2026 Latte Dock contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Drives GlowPoint offscreen and asserts its glow is painted with QtQuick.Shapes
// rather than the removed Qt5Compat RadialGradient/LinearGradient. The two corner
// glows and the middle band each become one Shape, so a fully-painted glow has
// three Shape descendants; the pre-port Qt5Compat build has zero.

import QtQuick
import QtTest
import QtQuick.Shapes

TestCase {
    id: testCase
    name: "GlowPoint"
    when: windowShown
    visible: true
    width: 200
    height: 200

    readonly property url glowUrl: Qt.resolvedUrl("../../declarativeimports/components/GlowPoint.qml")

    function countShapes(item) {
        var n = 0;
        if (item instanceof Shape) n++;
        if (item.children)
            for (var i = 0; i < item.children.length; i++) n += countShapes(item.children[i]);
        return n;
    }

    function makeGlow(props) {
        const component = Qt.createComponent(glowUrl);
        verify(component.status === Component.Ready, "GlowPoint.qml failed to compile: " + component.errorString());
        const glow = createTemporaryObject(component, testCase, props);
        verify(glow, "GlowPoint.qml failed to instantiate");
        return glow;
    }

    // The three gradient layers must be QtQuick.Shapes, not Qt5Compat effects.
    function test_glowPaintsWithShapes() {
        const glow = makeGlow({showGlow: true, size: 12, width: 80, height: 30, location: 4});
        compare(countShapes(glow), 3);
    }

    // Vertical edges drive the diagonal LinearGradient branch; still three Shapes.
    function test_verticalStillPaintsWithShapes() {
        const glow = makeGlow({showGlow: true, size: 12, width: 30, height: 80, location: 6});
        verify(glow.isVertical);
        compare(countShapes(glow), 3);
    }

    // Public API the dock binds to must survive the port.
    function test_publicApiPreserved() {
        const glow = makeGlow({showGlow: false, size: 10});
        compare(glow.showGlow, false);
        glow.showGlow = true;
        compare(glow.showGlow, true);
    }

    // The attention pulse has to drive animationColor all the way to the caller's
    // attentionColor and back down to basicColor. Green is used for the attention
    // color on purpose: it differs from basicColor (blue) and from the unused
    // "red" default, so a pulse that never reads attentionColor cannot reach it.
    function test_attentionPulseReachesAttentionColor() {
        const glow = makeGlow({showAttention: true, showGlow: false,
                               basicColor: "#0000ff", attentionColor: "#00ff00",
                               animation: 60, width: 20, height: 20});
        var maxGreen = 0;
        var maxBlue = 0;
        // Extract the channel as a Number inside the handler. Pushing the color
        // value itself into an array would store a live handle on the property,
        // so every entry would read back as whatever it holds at assert time.
        glow.animationColorChanged.connect(function () {
            maxGreen = Math.max(maxGreen, glow.animationColor.g);
            maxBlue = Math.max(maxBlue, glow.animationColor.b);
        });
        wait(400);
        verify(maxGreen > 0.9, "attention pulse never reached attentionColor (peak green " + maxGreen + ")");
        verify(maxBlue > 0.9, "attention pulse never returned to basicColor (peak blue " + maxBlue + ")");
    }

    // Records the channels of every animationColor change as plain Numbers.
    function recordSamples(glow) {
        const samples = [];
        glow.animationColorChanged.connect(function () {
            const c = glow.animationColor;
            samples.push({r: c.r, g: c.g, b: c.b});
        });
        return samples;
    }

    // The pulse has to ramp away from the idle colour, not from the hard-coded
    // default. Neither colour here has any red, so any red comes from the default.
    function test_firstAttentionPulseStartsFromBasicColor() {
        const glow = makeGlow({showAttention: false, showGlow: false,
                               basicColor: "#0000ff", attentionColor: "#00ff00",
                               animation: 200, width: 20, height: 20});
        const samples = recordSamples(glow);
        glow.showAttention = true;
        wait(300);
        verify(samples.length > 0, "attention pulse never changed animationColor");
        var maxRed = 0;
        for (var i = 0; i < samples.length; i++)
            maxRed = Math.max(maxRed, samples[i].r);
        verify(samples[0].b > 0.99 && samples[0].g < 0.01 && samples[0].r < 0.01,
               "first pulse did not start from basicColor (" + samples[0].r + "," + samples[0].g + "," + samples[0].b + ")");
        verify(maxRed < 0.01, "pulse passed through a color neither basicColor nor attentionColor has (red " + maxRed + ")");
    }

    // A later episode must not resume from the colour the interrupted one left on
    // the property, so the leftover is set explicitly to something unrelated.
    function test_repeatAttentionEpisodeStartsFromBasicColor() {
        const glow = makeGlow({showAttention: true, showGlow: false,
                               basicColor: "#0000ff", attentionColor: "#00ff00",
                               animation: 200, width: 20, height: 20});
        wait(100);
        glow.showAttention = false;
        wait(50);
        glow.animationColor = "#ffff00";
        const samples = recordSamples(glow);
        glow.showAttention = true;
        wait(300);
        verify(samples.length > 0, "repeat attention episode never changed animationColor");
        verify(samples[0].b > 0.99 && samples[0].g < 0.01 && samples[0].r < 0.01,
               "repeat episode did not start from basicColor (" + samples[0].r + "," + samples[0].g + "," + samples[0].b + ")");
    }

    // animationColor is a plain property that outlives the Loader wrapping the
    // pulse, so it still holds the first episode's interrupted mid-transition
    // color when the second episode begins. Its peak must still be attentionColor.
    function test_attentionPeakSurvivesRepeatEpisodes() {
        const glow = makeGlow({showAttention: true, showGlow: false,
                               basicColor: "#0000ff", attentionColor: "#00ff00",
                               animation: 60, width: 20, height: 20});
        wait(200);
        glow.showAttention = false;
        wait(120);
        glow.showAttention = true;
        var maxGreen = 0;
        glow.animationColorChanged.connect(function () {
            maxGreen = Math.max(maxGreen, glow.animationColor.g);
        });
        wait(400);
        verify(maxGreen > 0.9, "repeat attention episode peaked at a stale color (peak green " + maxGreen + ")");
    }
}
