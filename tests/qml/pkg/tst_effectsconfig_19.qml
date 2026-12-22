// Honest coverage for the dock Effects config page. The page reads a pile of
// ambient context objects (dialog, viewConfig, latteView, plasmoid) that only
// exist inside the live config dialog. We declare fake stand-ins with those
// exact ids in this file's scope and create the staged (instrumented) page
// inside this context so its free identifiers resolve. Every test below drives
// a real unit of the page and asserts the observable effect of running it:
// a configuration write, an indicator-type change, a tab-index change, or a
// viewConfig.setSticker side-effect.
import QtQuick
import QtTest
import Stage 1.0
import "../shared/TreeWalk.js" as TreeWalk

TestCase {
    id: root
    name: "EffectsConfig"
    when: windowShown
    visible: true
    width: 400
    height: 600

    readonly property url targetUrl: Stage.share("plasma/shells/org.kde.latte.shell/contents/configuration/pages/EffectsConfig.qml")

    property int stickerCalls: 0
    property var lastStickerArg: undefined

    // ---- Fake ambient context (ids match the free identifiers in the page) ----

    QtObject {
        id: configuration
        property bool appletShadowsEnabled: true
        property int shadowSize: 30
        property int shadowOpacity: 50
        property int shadowColorType: 0
        property string shadowColor: "080808"
        property bool animationsEnabled: true
        property int durationTime: 3
    }

    QtObject {
        id: indicatorObj
        property bool enabled: true
        property string type: "org.kde.latte.default"
        property var info: QtObject {
            property real minThicknessPadding: 0.0
        }
    }

    QtObject {
        id: latteView
        property var indicator: indicatorObj
    }

    QtObject {
        id: dialog
        property bool advancedLevel: true
        property real appliedWidth: 400
        property real optionsWidth: 360
        property real subGroupSpacing: 4
        property bool viewIsPanel: false
    }

    QtObject {
        id: viewConfig
        property bool isReady: true
        function setSticker(v) { root.stickerCalls++; root.lastStickerArg = v; }
    }

    QtObject {
        id: plasmoid
        property var configuration: configuration
        property int location: 4
    }

    // ---- Builder --------------------------------------------------------------

    function make() {
        const c = Qt.createComponent(targetUrl);
        verify(c.status === Component.Ready, "compile failed: " + c.errorString());
        const obj = createTemporaryObject(c, root, {width: 460, height: 900, visible: true});
        verify(obj, "instantiate failed: " + c.errorString());
        return obj;
    }

    // Direct property probes only — never wrapped to swallow a throw. If a probe
    // throws it is a real failure of the assumption and the test should surface it.
    function ownersWith(all, fnName) {
        const hits = [];
        for (var i = 0; i < all.length; i++) {
            const o = all[i];
            if (o && typeof o[fnName] === "function")
                hits.push(o);
        }
        return hits;
    }

    function onlyOwnerOf(all, fnName) {
        const hits = ownersWith(all, fnName);
        compare(hits.length, 1, "owners of " + fnName);
        return hits[0];
    }

    // Both shadow sliders own update*() that writes plasmoid.configuration when
    // the slider is not under the pointer. Call it directly and assert the write.
    // The shadow-colour and animation-duration rows gate on the button's pressed
    // state, so they need a delivered click rather than an emitted clicked().
    function test_durationButtonsWriteDurationTime() {
        const page = make();
        const btns = TreeWalk.all(page).filter(function (o) {
            return o.hasOwnProperty("duration") && typeof o.duration === "number"
                    && typeof o.checkable === "boolean";
        });
        verify(btns.length >= 3, "expected the duration buttons, got " + btns.length);

        var exercised = 0;
        for (var i = 0; i < btns.length; i++) {
            if (!btns[i].visible || btns[i].width <= 0)
                continue;
            plasmoid.configuration.durationTime = -1;
            mouseClick(btns[i], btns[i].width / 2, btns[i].height / 2);
            compare(plasmoid.configuration.durationTime, btns[i].duration);
            exercised++;
        }
        verify(exercised >= 3, "only exercised " + exercised + " duration buttons");
    }

    function test_shadowTypeButtonsWriteShadowColorType() {
        // The whole shadow-colour row is bound to enabled: showAppletShadow.checked,
        // and a disabled button takes no mouse events.
        plasmoid.configuration.appletShadowsEnabled = true;
        const page = make();
        const btns = TreeWalk.all(page).filter(function (o) {
            return o.hasOwnProperty("type") && typeof o.type === "number"
                    && typeof o.checkable === "boolean";
        });
        verify(btns.length >= 2, "expected the shadow buttons, got " + btns.length);

        var exercised = 0;
        for (var i = 0; i < btns.length; i++) {
            if (!btns[i].visible || btns[i].width <= 0)
                continue;
            plasmoid.configuration.shadowColorType = -1;
            mouseClick(btns[i], btns[i].width / 2, btns[i].height / 2);
            compare(plasmoid.configuration.shadowColorType, btns[i].type);
            exercised++;
        }
        verify(exercised >= 2, "only exercised " + exercised + " shadow buttons");
    }

    function test_update_functions() {
        const obj = make();
        const all = TreeWalk.all(obj);

        const sizeSlider = onlyOwnerOf(all, "updateShadowSize");
        verify(!sizeSlider.pressed, "size slider unexpectedly pressed");
        sizeSlider.value = 45;
        configuration.shadowSize = 0;
        sizeSlider.updateShadowSize();
        compare(configuration.shadowSize, 45, "updateShadowSize did not write value");

        const opSlider = onlyOwnerOf(all, "updateShadowOpacity");
        verify(!opSlider.pressed, "opacity slider unexpectedly pressed");
        opSlider.value = 70;
        configuration.shadowOpacity = 0;
        opSlider.updateShadowOpacity();
        compare(configuration.shadowOpacity, 70, "updateShadowOpacity did not write value");
    }

    // Component.onCompleted connects each slider's valueChanged to its update*().
    // Mutating value emits valueChanged, which (slider not pressed) writes config.
    function test_value_changed_connection() {
        const obj = make();
        const all = TreeWalk.all(obj);

        const sizeSlider = onlyOwnerOf(all, "updateShadowSize");
        verify(sizeSlider, "size slider not found");
        verify(!sizeSlider.pressed);
        configuration.shadowSize = 0;
        sizeSlider.value = 25;
        compare(configuration.shadowSize, 25, "valueChanged->updateShadowSize connection did not fire");
    }

    // tabBar.selectTab(type) maps the indicator type string to a currentIndex.
    function test_selecttab_sets_index() {
        const obj = make();
        const all = TreeWalk.all(obj);

        const tab = onlyOwnerOf(all, "selectTab");
        verify(tab, "selectTab owner not found");

        tab.currentIndex = -1;
        tab.selectTab("org.kde.latte.default");
        compare(tab.currentIndex, 0, "Latte type should select tab 0");

        tab.currentIndex = -1;
        tab.selectTab("org.kde.latte.plasma");
        compare(tab.currentIndex, 1, "Plasma type should select tab 1");

        // An unknown type matches none of the branches and leaves the index put.
        tab.currentIndex = 1;
        tab.selectTab("org.kde.latte.does-not-exist");
        compare(tab.currentIndex, 1, "unknown type must not change the index");
    }

    // Each TabButton's onCheckedChanged writes latteView.indicator.type when it
    // becomes the checked tab. Moving currentIndex checks the matching button and
    // fires that handler; assert the indicator type it wrote.
    function test_tab_checked_writes_indicator_type() {
        const obj = make();
        const all = TreeWalk.all(obj);

        const tab = onlyOwnerOf(all, "selectTab");
        verify(tab, "selectTab owner not found");

        indicatorObj.type = "scratch";
        tab.currentIndex = 1;
        compare(indicatorObj.type, "org.kde.latte.plasma",
                "checking the Plasma tab should write the plasma indicator type");

        tab.currentIndex = 0;
        compare(indicatorObj.type, "org.kde.latte.default",
                "checking the Latte tab should write the default indicator type");
    }

    function findStack(all) {
        const stacks = all.filter(function (o) {
            return o && typeof o.push === "function" && typeof o.replace === "function"
                    && o.hasOwnProperty("currentItem");
        });
        compare(stacks.length, 1, "StackViews on the page");
        return stacks[0];
    }

    // The StackView Connections.onCurrentItemChanged routes the pushed item's
    // type back through tabBar.selectTab() when viewConfig.isReady.
    function test_stackview_routes_to_selecttab() {
        const obj = make();
        const all = TreeWalk.all(obj);

        const tab = onlyOwnerOf(all, "selectTab");
        verify(tab, "selectTab owner not found");

        const stack = findStack(all);
        verify(stack, "indicatorsStackView not found");

        tab.currentIndex = 0;
        const plasmaItem = Qt.createQmlObject(
            'import QtQuick; Item { property string type: "org.kde.latte.plasma" }',
            root, "stackItem");
        stack.push(plasmaItem);
        // onCurrentItemChanged -> selectTab("org.kde.latte.plasma") -> index 1.
        tryCompare(tab, "currentIndex", 1, 2000,
                   "pushing a plasma item should route to tab 1");
    }

    // The sub-options stack hands both halves of a page swap to the shared
    // SlidingReplaceTransition. This copy slides by its own width, and the direction has to
    // stay a live binding: IndicatorConfigUiManager writes forwardSliding right before it
    // calls replace().
    function test_stackview_slides_through_the_shared_transition() {
        const obj = make();
        const all = TreeWalk.all(obj);

        const stack = findStack(all);
        verify(stack, "indicatorsStackView not found");

        compare(stack.replaceEnter.entering, true, "replaceEnter must be the entering half");
        compare(stack.replaceExit.entering, false, "replaceExit must be the leaving half");
        compare(stack.replaceEnter.slideWidth, stack.width, "this stack slides by its own width");
        compare(stack.replaceExit.slideWidth, stack.width);

        stack.forwardSliding = false;
        compare(stack.replaceEnter.forward, false, "the slide direction must follow forwardSliding");
        compare(stack.replaceExit.forward, false);
    }

    // The three HeaderSwitch rows expose a pressed() signal the page binds with
    // onPressed: to flip a configuration / indicator boolean. Emit the signal and
    // assert the toggle. Each header is matched by the boolean it owns.
    function test_header_switch_toggles() {
        const obj = make();
        const all = TreeWalk.all(obj);

        // HeaderSwitch declares `signal pressed()` so it carries pressed() as an
        // invokable; filter to the three page-level ones by their `text`.
        function headerSwitch(prefix) {
            const hits = ownersWith(all, "pressed").filter(function (o) {
                return o.text !== undefined && o.text.indexOf(prefix) === 0;
            });
            compare(hits.length, 1, "header switches starting with " + prefix);
            return hits[0];
        }
        const shadowSw = headerSwitch("Shadows");
        const animSw = headerSwitch("Animations");
        const indSw = headerSwitch("Indicators");

        const wasShadow = configuration.appletShadowsEnabled;
        shadowSw.pressed();
        compare(configuration.appletShadowsEnabled, !wasShadow, "Shadows header did not toggle");

        const wasAnim = configuration.animationsEnabled;
        animSw.pressed();
        compare(configuration.animationsEnabled, !wasAnim, "Animations header did not toggle");

        const wasInd = indicatorObj.enabled;
        indSw.pressed();
        compare(indicatorObj.enabled, !wasInd, "Indicators header did not toggle");
    }

    // A QML MouseArea exposes clicked/containsMouse/pressAndHold as inherited
    // members (so hasOwnProperty is useless here); probe the prototype directly.
    function isMouseArea(o) {
        return o && typeof o.clicked === "function"
                && o.containsMouse !== undefined
                && o.pressAndHold !== undefined;
    }

    // The user-color swatch MouseArea.onClicked selects UserColorShadow (== 2),
    // tells viewConfig to raise the sticker, and arms the color-dialog loader.
    // The page has several MouseAreas; only the swatch one touches these mocks,
    // so click them all and assert the swatch's specific net effect.
    function test_user_color_click() {
        const obj = make();
        const all = TreeWalk.all(obj);

        const areas = [];
        for (var i = 0; i < all.length; i++) {
            if (isMouseArea(all[i]))
                areas.push(all[i]);
        }
        verify(areas.length > 0, "no MouseArea found in the page");

        const before = root.stickerCalls;
        configuration.shadowColorType = 99;
        for (var k = 0; k < areas.length; k++)
            areas[k].clicked(null);

        compare(configuration.shadowColorType, 2, "swatch click should select UserColorShadow (2)");
        compare(root.stickerCalls, before + 1, "swatch click should call viewConfig.setSticker exactly once");
        compare(root.lastStickerArg, true, "swatch click should raise the sticker (true)");
    }

    // colorDialogLoader is the only object in the tree carrying a showDialog
    // flag; arming it instantiates the ColorDialog synchronously (its
    // Component.onCompleted seeds selectedColor and calls open(), which is
    // harmless offscreen -- the earlier swatch-click test already proved that).
    function armColorDialog(all) {
        const loaders = all.filter(function (o) { return o && o.showDialog !== undefined && o.active !== undefined; });
        compare(loaders.length, 1, "objects carrying showDialog");
        const ldr = loaders[0];
        ldr.showDialog = true;
        verify(ldr.item, "ColorDialog did not instantiate");
        return ldr;
    }

    // onAccepted strips the '#' off selectedColor into the config, disarms the
    // loader and drops the sticker. accepted() is a plain no-arg signal on the
    // dialog, so emitting it drives the handler directly.
    function test_color_dialog_accepted() {
        const obj = make();
        const all = TreeWalk.all(obj);
        const ldr = armColorDialog(all);
        const dlg = ldr.item;

        dlg.selectedColor = "#abcdef";
        configuration.shadowColor = "080808";
        const before = root.stickerCalls;
        dlg.accepted();

        compare(configuration.shadowColor, "abcdef", "accept should store the chosen color without '#'");
        compare(ldr.showDialog, false, "accept should disarm the dialog loader");
        compare(root.stickerCalls, before + 1, "accept should call setSticker once");
        compare(root.lastStickerArg, false, "accept should drop the sticker");
    }

    // onRejected disarms the loader and drops the sticker but must leave the
    // stored color alone.
    function test_color_dialog_rejected() {
        const obj = make();
        const all = TreeWalk.all(obj);
        const ldr = armColorDialog(all);
        const dlg = ldr.item;

        configuration.shadowColor = "12ab34";
        const before = root.stickerCalls;
        dlg.rejected();

        compare(configuration.shadowColor, "12ab34", "reject must not touch the stored color");
        compare(ldr.showDialog, false, "reject should disarm the dialog loader");
        compare(root.stickerCalls, before + 1, "reject should call setSticker once");
        compare(root.lastStickerArg, false, "reject should drop the sticker");
    }

    // The custom indicator button's onTypeChanged routes back into
    // tabBar.selectTab when its type matches the view's current indicator type.
    // Assigning the mock indicator's type first (tabBar.type follows it by
    // binding) and then the button's own type fires the handler; landing on tab
    // index 2 proves the selectTab(type) call ran through the custom branch.
    function test_custom_indicator_type_routes_to_tab() {
        const obj = make();
        const all = TreeWalk.all(obj);

        const tab = onlyOwnerOf(all, "selectTab");
        verify(tab, "selectTab owner not found");
        const custom = onlyOwnerOf(all, "updateButtonInformation");
        verify(custom, "custom indicator button not found");

        tab.currentIndex = 0;        // latteBtn checks and rewrites indicator.type...
        indicatorObj.type = "org.kde.latte.custom.probe";   // ...so retarget it afterwards
        custom.type = "org.kde.latte.custom.probe";
        compare(tab.currentIndex, 2, "matching type change should select the custom tab");
    }
}
