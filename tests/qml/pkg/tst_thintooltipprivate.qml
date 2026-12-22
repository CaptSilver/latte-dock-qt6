// The showIsBlockedFromApplet Binding of the containment's ThinTooltipPrivate is
// true when any child of the start, main or end layout is expanded or carries a
// thin-tooltip communicator that blocks the tooltip. Neither condition looks at the
// applet's index. The component reads root.dragOverlay (its isBindingUpdateEnabled
// guard), declared here on the TestCase.
import QtQuick
import QtTest
import Stage 1.0

TestCase {
    id: root
    name: "ThinTooltipPrivate"
    when: windowShown

    property var dragOverlay: null

    readonly property url targetUrl: Stage.share("plasma/plasmoids/org.kde.latte.containment/contents/ui/abilities/privates/ThinTooltipPrivate.qml")

    Component {
        id: appletComp
        Item {
            property int index: -1
            property bool isExpanded: false
            property var communicator: null
        }
    }

    Component {
        id: communicatorComp
        QtObject {
            property bool thinTooltipIsSupported: true
            property QtObject bridge: QtObject {
                property QtObject thinTooltip: QtObject {
                    property QtObject client: QtObject {
                        property QtObject local: QtObject {
                            property bool showIsBlocked: false
                        }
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

    function makeApplet(parentLayout, idx, opts) {
        opts = opts || {};
        const a = appletComp.createObject(parentLayout, {index: idx, isExpanded: opts.expanded === true});
        verify(a, "applet create failed");
        if (opts.communicator === true) {
            const comm = communicatorComp.createObject(a, {});
            verify(comm, "communicator create failed");
            comm.bridge.thinTooltip.client.local.showIsBlocked = opts.blocked === true;
            a.communicator = comm;
        }
        return a;
    }

    function make(layoutsItem) {
        const c = Qt.createComponent(targetUrl);
        verify(c.status === Component.Ready, "compile failed: " + c.errorString());
        const obj = createTemporaryObject(c, root, {layouts: layoutsItem});
        verify(obj, "instantiate failed");
        return obj;
    }

    function newLayouts() {
        const L = layoutsComp.createObject(root, {});
        verify(L, "layouts create failed");
        return L;
    }

    function test_nothingBlocking() {
        const L = newLayouts();
        makeApplet(L.startLayout, 0);
        makeApplet(L.endLayout, 1, {communicator: true});
        compare(make(L).showIsBlockedFromApplet, false);
    }

    function test_expandedChildWithoutCommunicatorBlocks() {
        const L = newLayouts();
        makeApplet(L.mainLayout, 0, {expanded: true});
        compare(make(L).showIsBlockedFromApplet, true);
    }

    function test_communicatorThatBlocksTheTooltip() {
        const L = newLayouts();
        makeApplet(L.endLayout, 2, {communicator: true, blocked: true});
        compare(make(L).showIsBlockedFromApplet, true);
    }

    function test_negativeIndexAppletStillBlocks() {
        const L = newLayouts();
        makeApplet(L.startLayout, -1, {expanded: true});
        const m = make(L);
        compare(m.showIsBlockedFromApplet, true, "an expanded applet with index -1 blocks");

        const L2 = newLayouts();
        makeApplet(L2.endLayout, -1, {communicator: true, blocked: true});
        compare(make(L2).showIsBlockedFromApplet, true, "a blocking communicator at index -1 blocks");
    }

    function test_followsAChangeAfterConstruction() {
        const L = newLayouts();
        const a = makeApplet(L.mainLayout, 0);
        const m = make(L);
        compare(m.showIsBlockedFromApplet, false);
        a.isExpanded = true;
        compare(m.showIsBlockedFromApplet, true);
        a.isExpanded = false;
        compare(m.showIsBlockedFromApplet, false);
    }
}
