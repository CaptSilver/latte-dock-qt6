// Coverage for the shell's TypeSelection, the Dock/Panel preset buttons in the
// settings dialog. Pressing a button applies a preset by assigning
// plasmoid.configuration keys. The configuration mock below is a QtObject that
// holds only the keys containment/package/contents/config/main.xml declares
// among those the presets write, so a write to any other name throws and
// stops the handler. Every value the tests assert differs from the value
// init() leaves behind, so an assertion cannot pass on the reset state.
import QtQuick
import QtTest
import Stage 1.0
import org.kde.latte.core 0.2 as LatteCore
import org.kde.latte.private.containment 0.1 as LatteContainment

TestCase {
    id: root
    name: "TypeSelection"
    when: windowShown
    visible: true
    width: 300
    height: 200

    readonly property url targetUrl: Stage.share("plasma/shells/org.kde.latte.shell/contents/controls/TypeSelection.qml")

    // The control resolves i18n* unqualified; returning the message lets the
    // buttons be found by their label.
    function i18n(msg) { return msg; }
    function i18nc(ctx, msg) { return msg; }

    property var requestedTypes: []

    QtObject { id: visibilityObj; property int mode: -1 }
    QtObject {
        id: latteView
        property int type: LatteCore.Types.DockView
        property var visibility: visibilityObj
        function userRequestedViewType(t) { root.requestedTypes.push(t); }
    }
    QtObject {
        id: configuration
        property int alignment: -1
        property bool useThemePanel: false
        property int panelSize: -1
        property bool panelShadows: false
        property bool appletShadowsEnabled: false
        property int zoomLevel: -1
        property bool titleTooltips: true
        property bool dragActiveWindowEnabled: false
        property int scrollAction: -1
        property bool autoSizeEnabled: false
        property bool solidBackgroundForMaximized: true
        property bool backgroundOnlyOnMaximized: true
        property bool disablePanelShadowForMaximized: true
        property bool plasmaBackgroundForPopups: false
        property bool floatingInternalGapIsForced: false
        property int backgroundRadius: 7
        property int backgroundShadowSize: 7
    }
    QtObject { id: plasmoid; property var configuration: configuration }

    function init() {
        requestedTypes = [];
        latteView.type = LatteCore.Types.DockView;
        visibilityObj.mode = -1;
        configuration.alignment = -1;
        configuration.useThemePanel = false;
        configuration.panelSize = -1;
        configuration.panelShadows = false;
        configuration.appletShadowsEnabled = false;
        configuration.zoomLevel = -1;
        configuration.titleTooltips = true;
        configuration.dragActiveWindowEnabled = false;
        configuration.scrollAction = -1;
        configuration.autoSizeEnabled = false;
        configuration.solidBackgroundForMaximized = true;
        configuration.backgroundOnlyOnMaximized = true;
        configuration.disablePanelShadowForMaximized = true;
        configuration.plasmaBackgroundForPopups = false;
        configuration.floatingInternalGapIsForced = false;
        configuration.backgroundRadius = 7;
        configuration.backgroundShadowSize = 7;
    }

    function createControl() {
        const c = Qt.createComponent(targetUrl);
        verify(c.status === Component.Ready, c.errorString());
        const obj = createTemporaryObject(c, root, {});
        verify(obj !== null);
        return obj;
    }

    function button(item, label) {
        for (let i = 0; i < item.children.length; ++i) {
            if (item.children[i].text === label) {
                const b = item.children[i];
                verify(b.enabled);
                verify(b.width > 0);
                return b;
            }
        }
        fail("no button labelled " + label);
        return null;
    }

    function pressAndRelease(b) {
        mousePress(b, b.width / 2, b.height / 2);
        mouseRelease(b, b.width / 2, b.height / 2);
    }

    function test_panelPreset_writesEveryKey() {
        const ctl = createControl();
        latteView.type = LatteCore.Types.DockView;
        configuration.floatingInternalGapIsForced = true;
        configuration.autoSizeEnabled = true;
        configuration.appletShadowsEnabled = true;
        pressAndRelease(button(ctl, "Panel"));

        compare(root.requestedTypes.length, 1);
        compare(root.requestedTypes[0], LatteCore.Types.PanelView);
        compare(visibilityObj.mode, LatteCore.Types.AlwaysVisible);
        compare(configuration.alignment, LatteCore.Types.Justify);
        compare(configuration.useThemePanel, true);
        compare(configuration.panelSize, 100);
        compare(configuration.panelShadows, true);
        compare(configuration.appletShadowsEnabled, false);
        compare(configuration.zoomLevel, 0);
        compare(configuration.titleTooltips, false);
        compare(configuration.dragActiveWindowEnabled, true);
        compare(configuration.autoSizeEnabled, false);
        compare(configuration.backgroundOnlyOnMaximized, false);
        compare(configuration.disablePanelShadowForMaximized, false);
        compare(configuration.plasmaBackgroundForPopups, true);
        compare(configuration.floatingInternalGapIsForced, false);
        compare(configuration.backgroundRadius, -1);
        compare(configuration.backgroundShadowSize, -1);
    }

    function test_dockPreset_writesEveryKey() {
        const ctl = createControl();
        latteView.type = LatteCore.Types.PanelView;
        configuration.dragActiveWindowEnabled = true;
        configuration.plasmaBackgroundForPopups = true;
        pressAndRelease(button(ctl, "Dock"));

        compare(root.requestedTypes.length, 1);
        compare(root.requestedTypes[0], LatteCore.Types.DockView);
        compare(visibilityObj.mode, LatteCore.Types.DodgeActive);
        compare(configuration.alignment, LatteCore.Types.Center);
        compare(configuration.useThemePanel, true);
        compare(configuration.panelSize, 5);
        compare(configuration.appletShadowsEnabled, true);
        compare(configuration.zoomLevel, 16);
        compare(configuration.dragActiveWindowEnabled, false);
        compare(configuration.scrollAction, LatteContainment.Types.ScrollNone);
        compare(configuration.autoSizeEnabled, true);
        compare(configuration.solidBackgroundForMaximized, false);
        compare(configuration.backgroundOnlyOnMaximized, false);
        compare(configuration.disablePanelShadowForMaximized, false);
        compare(configuration.plasmaBackgroundForPopups, false);
        compare(configuration.floatingInternalGapIsForced, true);
    }

    function test_pressingTheCurrentTypeChangesNothing() {
        const ctl = createControl();
        latteView.type = LatteCore.Types.DockView;
        pressAndRelease(button(ctl, "Dock"));

        compare(root.requestedTypes.length, 0);
        compare(configuration.panelSize, -1);
    }
}
