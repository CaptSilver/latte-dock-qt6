// Coverage for the UserRequests client ability (abilities/client/UserRequests.qml).
// It re-emits its own sglViewType whenever the current bridge's userRequests
// emits one. `bridge` is `property Item`, so a QtObject mock would silently stay
// null; both mocks are real Items. The forwarding has to follow a bridge or a
// bridge.userRequests that is replaced, cleared or still missing, without
// warnings.
import QtQuick
import QtTest
import Stage 1.0

TestCase {
    id: root
    name: "UserRequestsClient"
    when: windowShown

    Component {
        id: sourceComponent
        Item { signal sglViewType(int viewType) }
    }

    Component {
        id: bridgeComponent
        Item { property Item userRequests: null }
    }

    Component {
        id: signalSpyComponent
        SignalSpy {}
    }

    readonly property url targetUrl: Stage.qmlModule("org/kde/latte/abilities/client/UserRequests.qml")

    // A bridge whose userRequests is a fresh source.
    function makeBridge() {
        const bridge = createTemporaryObject(bridgeComponent, root, {});
        const source = createTemporaryObject(sourceComponent, root, {});
        verify(bridge && source, "mocks failed");
        bridge.userRequests = source;
        return bridge;
    }

    function make(props) {
        const c = Qt.createComponent(targetUrl);
        verify(c.status === Component.Ready, "compile failed: " + c.errorString());
        const obj = createTemporaryObject(c, root, props);
        verify(obj, "instantiate failed");
        return obj;
    }

    function spyOn(obj) {
        return createTemporaryObject(signalSpyComponent, root,
                                     {target: obj, signalName: "sglViewType"});
    }

    function test_bridgeSetAfterCreation_forwardsViewType() {
        const obj = make({});
        const spy = spyOn(obj);
        const bridge = makeBridge();

        obj.bridge = bridge;
        compare(obj.isActive, true);
        bridge.userRequests.sglViewType(2);

        compare(spy.count, 1);
        compare(spy.signalArguments[0][0], 2);
    }

    function test_bridgeGivenAtCreation_forwardsOnce() {
        const bridge = makeBridge();
        const obj = make({bridge: bridge});
        const spy = spyOn(obj);

        bridge.userRequests.sglViewType(1);
        compare(spy.count, 1);
    }

    function test_bridgeReplaced_followsNewBridgeOnly() {
        const obj = make({});
        const spy = spyOn(obj);
        const bridgeA = makeBridge();
        const bridgeB = makeBridge();

        obj.bridge = bridgeA;
        obj.bridge = bridgeB;

        bridgeA.userRequests.sglViewType(1);
        compare(spy.count, 0);
        bridgeB.userRequests.sglViewType(7);
        compare(spy.count, 1);
        compare(spy.signalArguments[0][0], 7);
    }

    function test_bridgeCleared_stopsForwarding() {
        const obj = make({});
        const spy = spyOn(obj);
        const bridge = makeBridge();

        obj.bridge = bridge;
        obj.bridge = null;
        compare(obj.isActive, false);

        bridge.userRequests.sglViewType(1);
        compare(spy.count, 0);
    }

    function test_bridgeUserRequestsReplaced_followsNewSource() {
        const obj = make({});
        const spy = spyOn(obj);
        const bridge = makeBridge();
        const first = bridge.userRequests;
        const second = createTemporaryObject(sourceComponent, root, {});
        verify(second, "mock failed");

        obj.bridge = bridge;
        bridge.userRequests = second;

        first.sglViewType(1);
        compare(spy.count, 0);
        second.sglViewType(3);
        compare(spy.count, 1);
        compare(spy.signalArguments[0][0], 3);
    }

    function test_bridgeWithoutUserRequests_noWarningAndConnectsLater() {
        failOnWarning(/TypeError/);
        const obj = make({});
        const spy = spyOn(obj);
        const bridge = createTemporaryObject(bridgeComponent, root, {});
        verify(bridge, "mock failed");

        obj.bridge = bridge;
        compare(obj.isActive, true);

        const source = createTemporaryObject(sourceComponent, root, {});
        verify(source, "mock failed");
        bridge.userRequests = source;
        source.sglViewType(4);
        compare(spy.count, 1);
    }

    function test_bridgeDestroyed_noWarning() {
        failOnWarning(/TypeError/);
        const obj = make({});
        const bridge = bridgeComponent.createObject(root, {});
        verify(bridge, "mock failed");

        obj.bridge = bridge;
        bridge.destroy();
        tryCompare(obj, "bridge", null, 3000);
        compare(obj.isActive, false);
    }
}
