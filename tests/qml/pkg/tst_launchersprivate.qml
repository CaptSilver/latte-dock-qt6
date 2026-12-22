// The two stealing-applet Bindings of the containment's LaunchersPrivate walk the
// start, main and end layouts and settle on the FIRST applet that is stealing
// dropped launchers, so the start layout wins over main and main over end.
// LaunchersPrivate is a plain Item, so it is loaded directly with a mock layouts
// handed in at construction. `appletStealingDroppedLaunchers` is a `property Item`:
// the mock client must be an Item or the binding's assignment fails and the
// property stays null.
import QtQuick
import QtTest
import Stage 1.0

TestCase {
    id: root
    name: "LaunchersPrivate"
    when: windowShown

    readonly property url targetUrl: Stage.share("plasma/plasmoids/org.kde.latte.containment/contents/ui/abilities/privates/LaunchersPrivate.qml")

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
            property bool launchersAreSupported: true
            property QtObject bridge: QtObject {
                property QtObject launchers: QtObject {
                    property Item client: Item {
                        property bool isStealingDroppedLaunchers: false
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

    // An applet parented into the given sub-layout, with a launchers communicator.
    function makeApplet(parentLayout, idx, stealing, supported) {
        const a = appletComp.createObject(parentLayout, {index: idx});
        verify(a, "applet create failed");
        const comm = communicatorComp.createObject(a, {launchersAreSupported: supported !== false});
        verify(comm, "communicator create failed");
        comm.bridge.launchers.client.isStealingDroppedLaunchers = stealing === true;
        a.communicator = comm;
        return a;
    }

    function clientOf(applet) {
        return applet.communicator.bridge.launchers.client;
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
        // the walk runs start, main, end, so a last-wins walk would settle on the main applet
        const mainApplet = makeApplet(L.mainLayout, 3, true);
        const startApplet = makeApplet(L.startLayout, 1, true);

        const m = make(L);
        compare(m.appletIdStealingDroppedLaunchers, 1);
        compare(m.appletStealingDroppedLaunchers, clientOf(startApplet));
        compare(m.hasStealingApplet, true);

        // the start applet stops stealing: both move to the main one
        clientOf(startApplet).isStealingDroppedLaunchers = false;
        compare(m.appletIdStealingDroppedLaunchers, 3);
        compare(m.appletStealingDroppedLaunchers, clientOf(mainApplet));

        // and with nobody stealing they fall back
        clientOf(mainApplet).isStealingDroppedLaunchers = false;
        compare(m.appletIdStealingDroppedLaunchers, -1);
        compare(m.appletStealingDroppedLaunchers, null);
        compare(m.hasStealingApplet, false);
    }

    function test_mainWinsOverEnd() {
        const L = layoutsComp.createObject(root, {});
        verify(L, "layouts create failed");
        const endApplet = makeApplet(L.endLayout, 9, true);
        const mainApplet = makeApplet(L.mainLayout, 4, true);

        const m = make(L);
        compare(m.appletIdStealingDroppedLaunchers, 4);
        compare(m.appletStealingDroppedLaunchers, clientOf(mainApplet));

        clientOf(mainApplet).isStealingDroppedLaunchers = false;
        compare(m.appletIdStealingDroppedLaunchers, 9);
        compare(m.appletStealingDroppedLaunchers, clientOf(endApplet));
    }

    function test_appletsWithoutIndexOrSupportAreIgnored() {
        const L = layoutsComp.createObject(root, {});
        verify(L, "layouts create failed");
        makeApplet(L.startLayout, -1, true);
        makeApplet(L.mainLayout, 2, true, false);
        const m = make(L);
        compare(m.appletIdStealingDroppedLaunchers, -1,
                "a negative index or an unsupported communicator never steals");
        compare(m.appletStealingDroppedLaunchers, null);
    }

    function test_bindingsFollowAppletsAddedAfterConstruction() {
        const L = layoutsComp.createObject(root, {});
        verify(L, "layouts create failed");
        const m = make(L);
        compare(m.appletIdStealingDroppedLaunchers, -1);

        const a = makeApplet(L.endLayout, 7, false);
        compare(m.appletIdStealingDroppedLaunchers, -1);
        clientOf(a).isStealingDroppedLaunchers = true;
        compare(m.appletIdStealingDroppedLaunchers, 7);
        compare(m.appletStealingDroppedLaunchers, clientOf(a));
    }
}
