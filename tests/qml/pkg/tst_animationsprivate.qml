// The requirements.zoomFactor Binding of the containment's AnimationsPrivate takes
// the largest zoomFactor over every animations-capable applet in the start, main and
// end layouts, seeded with 1.0, ignoring applets with a negative index.
import QtQuick
import QtTest
import Stage 1.0

TestCase {
    id: root
    name: "AnimationsPrivate"
    when: windowShown

    readonly property url targetUrl: Stage.share("plasma/plasmoids/org.kde.latte.containment/contents/ui/abilities/privates/AnimationsPrivate.qml")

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
            property bool animationsAreSupported: true
            property QtObject bridge: QtObject {
                property QtObject animations: QtObject {
                    property QtObject client: QtObject {
                        property QtObject requirements: QtObject {
                            property real zoomFactor: 1.0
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

    function makeApplet(parentLayout, idx, zoom, supported) {
        const a = appletComp.createObject(parentLayout, {index: idx});
        verify(a, "applet create failed");
        const comm = communicatorComp.createObject(a, {animationsAreSupported: supported !== false});
        verify(comm, "communicator create failed");
        comm.bridge.animations.client.requirements.zoomFactor = zoom;
        a.communicator = comm;
        return a;
    }

    function make(layoutsItem) {
        const c = Qt.createComponent(targetUrl);
        verify(c.status === Component.Ready, "compile failed: " + c.errorString());
        const obj = createTemporaryObject(c, root, {layouts: layoutsItem});
        verify(obj, "instantiate failed");
        return obj;
    }

    function test_emptyLayoutsKeepTheSeed() {
        const L = layoutsComp.createObject(root, {});
        verify(L, "layouts create failed");
        const m = make(L);
        compare(m.requirements.zoomFactor, 1.0);
    }

    function test_largestZoomFactorWinsAndFollowsChanges() {
        const L = layoutsComp.createObject(root, {});
        verify(L, "layouts create failed");
        const startApplet = makeApplet(L.startLayout, 0, 1.3);
        makeApplet(L.endLayout, 5, 1.6);
        makeApplet(L.mainLayout, -1, 2.0);
        makeApplet(L.mainLayout, 3, 2.5, false);

        const m = make(L);
        compare(m.requirements.zoomFactor, 1.6,
                "the negative-index and unsupported applets do not count");

        startApplet.communicator.bridge.animations.client.requirements.zoomFactor = 1.8;
        compare(m.requirements.zoomFactor, 1.8);
    }
}
