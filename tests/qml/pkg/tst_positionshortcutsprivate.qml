// The appletIdStealingPositionShortcuts Binding of the containment's
// PositionShortcutsPrivate walks the start, main and end layouts and settles on the
// FIRST applet that steals the global position shortcuts: start over main over end,
// and an applet with a negative index never counts. PositionShortcutsPrivate reads
// the unqualified name `shortcutsEngine` (its badges Binding), declared here on the
// TestCase.
import QtQuick
import QtTest
import Stage 1.0

TestCase {
    id: root
    name: "PositionShortcutsPrivate"
    when: windowShown

    property var shortcutsEngine: null

    readonly property url targetUrl: Stage.share("plasma/plasmoids/org.kde.latte.containment/contents/ui/abilities/privates/PositionShortcutsPrivate.qml")

    Component {
        id: appletComp
        Item {
            property int index: -1
            property var communicator: null
        }
    }

    Component {
        id: communicatorComp
        QtObject {
            property bool positionShortcutsAreSupported: true
            property QtObject bridge: QtObject {
                property QtObject shortcuts: QtObject {
                    property QtObject client: QtObject {
                        property bool isStealingGlobalPositionShortcuts: false
                    }
                }
            }
        }
    }

    Component {
        id: layoutsComp
        Item {
            property Item startLayout: Item {}
            property Item mainLayout: Item {}
            property Item endLayout: Item {}
        }
    }

    function makeApplet(parentLayout, idx, stealing) {
        const a = appletComp.createObject(parentLayout, {index: idx});
        verify(a, "applet create failed");
        const comm = communicatorComp.createObject(a, {});
        verify(comm, "communicator create failed");
        comm.bridge.shortcuts.client.isStealingGlobalPositionShortcuts = stealing === true;
        a.communicator = comm;
        return a;
    }

    function clientOf(applet) {
        return applet.communicator.bridge.shortcuts.client;
    }

    function make(layoutsItem) {
        const c = Qt.createComponent(targetUrl);
        verify(c.status === Component.Ready, "compile failed: " + c.errorString());
        const obj = createTemporaryObject(c, root, {layouts: layoutsItem});
        verify(obj, "instantiate failed");
        return obj;
    }

    function test_startLayoutStealerWinsOverMain() {
        const L = layoutsComp.createObject(root, {});
        verify(L, "layouts create failed");
        const mainApplet = makeApplet(L.mainLayout, 3, true);
        const startApplet = makeApplet(L.startLayout, 1, true);

        const m = make(L);
        compare(m.appletIdStealingPositionShortcuts, 1);
        compare(m.unifiedGlobalShortcuts, false);

        clientOf(startApplet).isStealingGlobalPositionShortcuts = false;
        compare(m.appletIdStealingPositionShortcuts, 3);

        clientOf(mainApplet).isStealingGlobalPositionShortcuts = false;
        compare(m.appletIdStealingPositionShortcuts, -1);
        compare(m.unifiedGlobalShortcuts, true);
    }

    function test_mainWinsOverEnd() {
        const L = layoutsComp.createObject(root, {});
        verify(L, "layouts create failed");
        makeApplet(L.endLayout, 8, true);
        const mainApplet = makeApplet(L.mainLayout, 4, true);

        const m = make(L);
        compare(m.appletIdStealingPositionShortcuts, 4);
        clientOf(mainApplet).isStealingGlobalPositionShortcuts = false;
        compare(m.appletIdStealingPositionShortcuts, 8);
    }

    function test_negativeIndexStealerIsIgnored() {
        const L = layoutsComp.createObject(root, {});
        verify(L, "layouts create failed");
        makeApplet(L.startLayout, -1, true);
        const m = make(L);
        compare(m.appletIdStealingPositionShortcuts, -1);
        compare(m.unifiedGlobalShortcuts, true);

        makeApplet(L.endLayout, 6, true);
        compare(m.appletIdStealingPositionShortcuts, 6,
                "the real stealer behind the ignored one is found");
    }

    function test_followsAnAppletThatStartsStealingLater() {
        const L = layoutsComp.createObject(root, {});
        verify(L, "layouts create failed");
        const a = makeApplet(L.mainLayout, 2, false);
        const m = make(L);
        compare(m.appletIdStealingPositionShortcuts, -1);
        clientOf(a).isStealingGlobalPositionShortcuts = true;
        compare(m.appletIdStealingPositionShortcuts, 2);
    }
}
