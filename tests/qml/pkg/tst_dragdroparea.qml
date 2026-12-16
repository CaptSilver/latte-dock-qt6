// Covers the containment's DragDropArea drop classification: isDroppingOnlyLaunchers
// decides whether a drag is a launcher drop for a tasks applet that takes dropped
// launchers. The handlers that receive a live DeclarativeDragDropEvent
// (onDragEnter / onDragMove / onDrop) are live-only and not claimed here.
//
// The target reads unqualified creation-context names; they are declared on this
// TestCase (id: root) and as document ids, shaped like the real objects:
//   root.dragInfo -> .entered                         (Connections target)
//   latteView     -> .containsDrag, .extendedInterface.isApplication(url)
import QtQuick
import QtTest
import Stage 1.0

TestCase {
    id: root
    name: "DragDropArea"
    when: windowShown

    readonly property url targetUrl: Stage.share("plasma/plasmoids/org.kde.latte.containment/contents/ui/DragDropArea.qml")

    property QtObject dragInfo: QtObject {
        property bool entered: false
    }

    // Records the urls it was asked about and answers from a flag.
    QtObject {
        id: latteView
        property bool containsDrag: false
        property QtObject extendedInterface: QtObject {
            property bool isAppAnswer: true
            property var asked: []
            function isApplication(url) { asked.push(url); return isAppAnswer; }
        }
    }

    function make() {
        const c = Qt.createComponent(targetUrl);
        verify(c.status === Component.Ready, "compile failed: " + c.errorString());
        const obj = createTemporaryObject(c, root, {});
        verify(obj, "instantiate failed");
        return obj;
    }

    // A mock drag event shaped like DeclarativeDragDropEvent for the pure helper.
    function mockEvent(opts) {
        return {
            mimeData: {
                formats: opts.formats !== undefined ? opts.formats : [],
                hasUrls: opts.hasUrls !== undefined ? opts.hasUrls : false,
                urls: opts.urls !== undefined ? opts.urls : []
            }
        };
    }

    function test_isDroppingOnlyLaunchers_asksForEveryUrl() {
        const area = make();

        latteView.extendedInterface.asked = [];
        latteView.extendedInterface.isAppAnswer = true;
        verify(area.isDroppingOnlyLaunchers(mockEvent({
            hasUrls: true,
            urls: ["applications:firefox.desktop", "applications:dolphin.desktop"]
        })));
        compare(latteView.extendedInterface.asked.length, 2);
        compare(latteView.extendedInterface.asked[0], "applications:firefox.desktop");

        latteView.extendedInterface.isAppAnswer = false;
        verify(!area.isDroppingOnlyLaunchers(mockEvent({
            hasUrls: true,
            urls: ["file:///tmp/x"]
        })));
    }

    function test_isDroppingOnlyLaunchers_plasmoidFirstIsNotLaunchers() {
        const area = make();
        verify(!area.isDroppingOnlyLaunchers(mockEvent({
            hasUrls: false,
            formats: ["text/x-plasmoidservicename"]
        })));
    }

    // every() over an empty list is true, so a text drag must be rejected before it.
    function test_isDroppingOnlyLaunchers_rejectsDragWithoutUrls() {
        const area = make();

        latteView.extendedInterface.asked = [];
        latteView.extendedInterface.isAppAnswer = true;
        verify(!area.isDroppingOnlyLaunchers(mockEvent({ hasUrls: false, formats: ["text/plain"] })));
        verify(!area.isDroppingOnlyLaunchers(mockEvent({ hasUrls: false, formats: [] })));
        compare(latteView.extendedInterface.asked.length, 0);
    }
}
