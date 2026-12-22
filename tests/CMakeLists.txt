# Only the tests link Qt6::Test, so it is asked for here and not for every build.
find_package(Qt6 ${QT_MIN_VERSION} CONFIG REQUIRED COMPONENTS Test)

include(ECMAddTests)

# Tests that build a Plasma::Corona, Containment or Applet, or that drive KDE services, run with
# an unreachable session bus: a Containment's KActivities::Info starts kactivitymanagerd, a real
# Corona registers its shortcuts with kglobalaccel, and those daemons write under their own
# environment, which an XDG redirect cannot stop. It is defined before the first test because
# CMake expands an unset variable to nothing, and the test then runs on the live bus.
set(LATTE_NO_SESSION_BUS "DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent")

ecm_add_test(indicatorsknsrctest.cpp
    TEST_NAME indicatorsknsrctest
    LINK_LIBRARIES Qt6::Test Qt6::Core KF6::ConfigCore
)

ecm_add_test(indicatormetadatatest.cpp
    TEST_NAME indicatormetadatatest
    LINK_LIBRARIES Qt6::Test Qt6::Core KF6::CoreAddons
)
# templateName() delegates to CoronaHelpers::strippedLatteName(), so the real shared source
# links here instead of the private copy this test used to assert against.
ecm_add_test(templatesnametest.cpp ${CMAKE_SOURCE_DIR}/app/coronahelpers.cpp
    TEST_NAME templatesnametest
    LINK_LIBRARIES Qt6::Test Qt6::Core KF6::ConfigCore
)
target_include_directories(templatesnametest PRIVATE ${CMAKE_SOURCE_DIR}/app)

ecm_add_test(storageroundtriptest.cpp
    TEST_NAME storageroundtriptest
    LINK_LIBRARIES Qt6::Test Qt6::Core KF6::ConfigCore
)
target_include_directories(storageroundtriptest PRIVATE ${CMAKE_SOURCE_DIR}/app)
# layoutName() delegates to CoronaHelpers::strippedLatteName(), so coronahelpers.cpp comes
# along; its header reaches only Qt + KConfigCore, already linked here.
ecm_add_test(abstractlayouttest.cpp ${CMAKE_SOURCE_DIR}/app/layout/abstractlayout.cpp
    ${CMAKE_SOURCE_DIR}/app/coronahelpers.cpp
    TEST_NAME abstractlayouttest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui KF6::ConfigCore Plasma::Plasma
)
target_include_directories(abstractlayouttest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/layout ${CMAKE_BINARY_DIR}/app)
ecm_add_test(datatypestest.cpp
    ${CMAKE_SOURCE_DIR}/app/data/genericdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/activitydata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/appletdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutcolordata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layouticondata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/errorinformationdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/errordata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/generictable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/viewdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/screendata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/viewstable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutstable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/preferencesdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/uniqueidinfo.cpp
    ${CMAKE_SOURCE_DIR}/app/tools/commontools.cpp
    TEST_NAME datatypestest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui KF6::ConfigCore Plasma::Plasma
)
target_include_directories(datatypestest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/data ${CMAKE_BINARY_DIR}/app)

ecm_add_test(settingsmodelstest.cpp
    ${CMAKE_SOURCE_DIR}/app/settings/exporttemplatedialog/appletsmodel.cpp
    ${CMAKE_SOURCE_DIR}/app/settings/screensdialog/screensmodel.cpp
    ${CMAKE_SOURCE_DIR}/app/data/genericdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/activitydata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/appletdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutcolordata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layouticondata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/errorinformationdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/errordata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/generictable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/viewdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/screendata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/viewstable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutstable.cpp
    ${CMAKE_SOURCE_DIR}/app/tools/commontools.cpp
    TEST_NAME settingsmodelstest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui KF6::ConfigCore KF6::I18n Plasma::Plasma
)
target_include_directories(settingsmodelstest PRIVATE
    ${CMAKE_SOURCE_DIR}/app
    ${CMAKE_SOURCE_DIR}/app/data
    ${CMAKE_SOURCE_DIR}/app/settings/exporttemplatedialog
    ${CMAKE_SOURCE_DIR}/app/settings/screensdialog
    ${CMAKE_BINARY_DIR}/app)

ecm_add_test(commontoolstest.cpp ${CMAKE_SOURCE_DIR}/app/tools/commontools.cpp
    TEST_NAME commontoolstest
    LINK_LIBRARIES Qt6::Test Qt6::Gui
)
target_include_directories(commontoolstest PRIVATE ${CMAKE_SOURCE_DIR}/app)

# screengeometrycalculator.cpp is the pure available-screen geometry math lifted
# out of Latte::Corona. Its header reaches only Qt + Plasma::Types enums, so the
# real source links directly with no View/Corona graph.
ecm_add_test(screengeometrycalculatortest.cpp ${CMAKE_SOURCE_DIR}/app/screengeometrycalculator.cpp
    TEST_NAME screengeometrycalculatortest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Plasma::Plasma
)
target_include_directories(screengeometrycalculatortest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)

# positionergeometry.h is the pure dock-window sizing/placement math lifted out
# of Positioner. Header-only: it reaches Qt, Plasma::Types, Latte::Types, and
# AbstractWindowInterface::Slide, but nothing from the View/Corona graph.
ecm_add_test(positionergeometrytest.cpp
    TEST_NAME positionergeometrytest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Plasma::Plasma)
target_include_directories(positionergeometrytest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/view ${CMAKE_BINARY_DIR}/app)
set_tests_properties(positionergeometrytest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# enabledbordersdecision.h is the pure panel-border and rounded-corner decision
# lifted out of Effects. Header-only: Qt, Plasma::Types, Latte::Types and
# KSvg::FrameSvg, nothing from the View/Corona graph.
ecm_add_test(enabledbordersdecisiontest.cpp
    TEST_NAME enabledbordersdecisiontest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Plasma::Plasma KF6::Svg)
target_include_directories(enabledbordersdecisiontest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/view ${CMAKE_BINARY_DIR}/app)
set_tests_properties(enabledbordersdecisiontest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# storagevalidator.cpp is the pure layout-integrity model and config builder lifted
# out of Storage. Its header reaches only Qt + KConfigCore + Data value types, so
# the real source links directly with no Corona/View graph.
ecm_add_test(storagevalidatortest.cpp
    ${CMAKE_SOURCE_DIR}/app/layouts/storagevalidator.cpp
    ${CMAKE_SOURCE_DIR}/app/data/genericdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/activitydata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/appletdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutcolordata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layouticondata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/errorinformationdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/errordata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/generictable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/viewdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/screendata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/viewstable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutstable.cpp
    ${CMAKE_SOURCE_DIR}/app/tools/commontools.cpp
    TEST_NAME storagevalidatortest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui KF6::ConfigCore Plasma::Plasma
)
target_include_directories(storagevalidatortest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/data ${CMAKE_SOURCE_DIR}/app/layouts ${CMAKE_BINARY_DIR}/app)
set_tests_properties(storagevalidatortest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# storageidremapper.cpp is the pure id-assignment algorithm lifted out of
# Storage::newUniqueIdsFile. Header reaches only Qt, so the real source links
# directly with no KConfig/Corona graph.
ecm_add_test(storageidremappertest.cpp ${CMAKE_SOURCE_DIR}/app/layouts/storageidremapper.cpp
    TEST_NAME storageidremappertest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
target_include_directories(storageidremappertest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/layouts ${CMAKE_BINARY_DIR}/app)
set_tests_properties(storageidremappertest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# coronahelpers.cpp is pure string/config logic lifted out of Latte::Corona
# (layout-file path checks + obsolete-config pruning). Header reaches only Qt +
# KConfigCore, so the real source links directly with no View/Corona graph.
ecm_add_test(coronahelperstest.cpp ${CMAKE_SOURCE_DIR}/app/coronahelpers.cpp
    TEST_NAME coronahelperstest
    LINK_LIBRARIES Qt6::Test Qt6::Core KF6::ConfigCore
)
target_include_directories(coronahelperstest PRIVATE ${CMAKE_SOURCE_DIR}/app)

# startuplayoutplanner.cpp is the pure startup layout-selection decision lifted out of
# Latte::Corona::load(). It depends only on the MemoryUsage enum in apptypes.h, so the
# real source links directly with no Corona graph.
ecm_add_test(startuplayoutplannertest.cpp ${CMAKE_SOURCE_DIR}/app/startuplayoutplanner.cpp
    TEST_NAME startuplayoutplannertest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
target_include_directories(startuplayoutplannertest PRIVATE ${CMAKE_SOURCE_DIR}/app)
set_tests_properties(startuplayoutplannertest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# startupplatform.cpp decides, before QApplication exists, whether the session can run the dock
# at all. It reads only the values it is handed, so the real source links with QtCore alone.
ecm_add_test(startupplatformtest.cpp ${CMAKE_SOURCE_DIR}/app/startupplatform.cpp
    TEST_NAME startupplatformtest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
target_include_directories(startupplatformtest PRIVATE ${CMAKE_SOURCE_DIR}/app)
set_tests_properties(startupplatformtest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# commandline.cpp holds main()'s option table, the --available-* printer and the startup
# layout choice. It reaches only Qt Core, KF6::I18n and apptypes.h, and takes the layouts
# on disk through an injected LayoutStore, so the real source links with no Importer.
ecm_add_test(commandlinetest.cpp ${CMAKE_SOURCE_DIR}/app/commandline.cpp
    TEST_NAME commandlinetest
    LINK_LIBRARIES Qt6::Test Qt6::Core KF6::I18n
)
target_include_directories(commandlinetest PRIVATE ${CMAKE_SOURCE_DIR}/app)
set_tests_properties(commandlinetest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# generictools.cpp is a bag of Settings::Generic free helpers (QStyleOption/QPainter
# painters + string/format/geometry helpers). Its header pulls in only Qt, so the
# real source links directly. It calls QApplication::style()/QStyle, so it needs
# Qt6::Widgets and a QApplication (QTEST_MAIN, offscreen QPA).
ecm_add_test(generictoolstest.cpp ${CMAKE_SOURCE_DIR}/app/settings/generic/generictools.cpp
    TEST_NAME generictoolstest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Widgets
)
target_include_directories(generictoolstest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/settings/generic)
set_tests_properties(generictoolstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Both custom menu-item widgets work out their popup width through QStyle::sizeFromContents,
# so this drives the real widgets behind a recording QProxyStyle. The generictools.cpp that
# layoutmenuitemwidget.cpp includes is a configure_file copy of app/settings/generic, so the
# tracked original is what links here.
ecm_add_test(menuitemsizehinttest.cpp
    ${CMAKE_SOURCE_DIR}/containmentactions/contextmenu/layoutmenuitemwidget.cpp
    ${CMAKE_SOURCE_DIR}/app/settings/viewsdialog/delegates/custommenuitemwidget.cpp
    ${CMAKE_SOURCE_DIR}/app/settings/generic/generictools.cpp
    ${CMAKE_SOURCE_DIR}/app/settings/generic/genericviewtools.cpp
    ${CMAKE_SOURCE_DIR}/app/data/genericdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/activitydata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/appletdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutcolordata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layouticondata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/errorinformationdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/errordata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/generictable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/viewdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/screendata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/viewstable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutstable.cpp
    ${CMAKE_SOURCE_DIR}/app/tools/commontools.cpp
    TEST_NAME menuitemsizehinttest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Widgets KF6::ConfigCore KF6::I18n Plasma::Plasma
)
target_include_directories(menuitemsizehinttest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/settings/generic ${CMAKE_BINARY_DIR}/app)
set_tests_properties(menuitemsizehinttest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The Activities cell delegate builds a real QPushButton + PersistentMenu, so a
# hand-built model drives it headless. activitiesdelegate.cpp includes
# layoutsmodel.h -> lattecorona.h, which is why the link list carries KSvg,
# XmlGui, Package, PlasmaQuick and Activities; that reach is compile-only, no
# Corona symbol is referenced, so this narrow source list links.
ecm_add_test(activitiesdelegatetest.cpp
    ${CMAKE_SOURCE_DIR}/app/settings/settingsdialog/delegates/activitiesdelegate.cpp
    ${CMAKE_SOURCE_DIR}/app/settings/generic/persistentmenu.cpp
    ${CMAKE_SOURCE_DIR}/app/settings/generic/generictools.cpp
    ${CMAKE_SOURCE_DIR}/app/data/genericdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/activitydata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/appletdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutcolordata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layouticondata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/errorinformationdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/errordata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/generictable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/viewdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/screendata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/viewstable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutstable.cpp
    ${CMAKE_SOURCE_DIR}/app/tools/commontools.cpp
    TEST_NAME activitiesdelegatetest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Widgets
        KF6::ConfigCore KF6::I18n KF6::IconThemes KF6::Svg KF6::XmlGui KF6::Package
        Plasma::Plasma Plasma::PlasmaQuick Plasma::Activities
)
target_include_directories(activitiesdelegatetest PRIVATE
    ${CMAKE_SOURCE_DIR}/app
    ${CMAKE_SOURCE_DIR}/app/settings/settingsdialog
    ${CMAKE_BINARY_DIR}/app)
set_tests_properties(activitiesdelegatetest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Compile-only: asserts the program agrees with libPlasmaQuick about the base
# class of PlasmaQuick::ConfigView. Instantiates nothing, so it needs no app
# sources -- but lattecorona.h drags in Plasma, KPackage and KXmlGui headers.
ecm_add_test(plasmaquickheaderstest.cpp
    TEST_NAME plasmaquickheaderstest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Quick
        KF6::ConfigCore KF6::I18n KF6::IconThemes KF6::Svg KF6::XmlGui KF6::Package
        Plasma::Plasma Plasma::PlasmaQuick Plasma::Activities
)
target_include_directories(plasmaquickheaderstest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(plasmaquickheaderstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# genericdialog.cpp has to be here even though the test never calls it:
# generichandler.cpp calls m_dialog->showInlineMessage, so the symbol must exist.
ecm_add_test(generichandlertest.cpp
    ${CMAKE_SOURCE_DIR}/app/settings/generic/generichandler.cpp
    ${CMAKE_SOURCE_DIR}/app/settings/generic/genericdialog.cpp
    TEST_NAME generichandlertest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Widgets KF6::I18n KF6::WidgetsAddons
)
target_include_directories(generichandlertest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/settings/generic)
set_tests_properties(generichandlertest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Drives the real diagnostic-output seam; main.cpp itself is excluded from the app
# object list every other test links (duplicate main), which is why this lives in
# its own translation unit. The parser it feeds is the real option table from
# commandline.cpp, so the switch names cannot drift from what main() registers.
ecm_add_test(debugoutputtest.cpp
    ${CMAKE_SOURCE_DIR}/app/debugoutput.cpp
    ${CMAKE_SOURCE_DIR}/app/commandline.cpp
    TEST_NAME debugoutputtest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui KF6::I18n
)
target_include_directories(debugoutputtest PRIVATE ${CMAKE_SOURCE_DIR}/app)
set_tests_properties(debugoutputtest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(coretoolstest.cpp
    ${CMAKE_SOURCE_DIR}/declarativeimports/core/tools.cpp
    ${CMAKE_SOURCE_DIR}/declarativeimports/core/environment.cpp
    ${CMAKE_SOURCE_DIR}/declarativeimports/core/extras.cpp
    ${CMAKE_SOURCE_DIR}/declarativeimports/core/quickwindowsystem.cpp
    TEST_NAME coretoolstest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Plasma::Plasma KF6::WindowSystem
)
target_include_directories(coretoolstest PRIVATE
    ${CMAKE_SOURCE_DIR}/declarativeimports/core)

ecm_add_test(bindingrestoremodetest.cpp
    TEST_NAME bindingrestoremodetest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
ecm_add_test(alternativescreateapplettest.cpp
    TEST_NAME alternativescreateapplettest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Qt6::Qml KF6::CoreAddons Plasma::Plasma Plasma::PlasmaQuick
)

ecm_add_test(sourceguardtest.cpp
    TEST_NAME sourceguardtest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
ecm_add_test(scriptguardtest.cpp
    TEST_NAME scriptguardtest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
ecm_add_test(sourcereadertest.cpp
    TEST_NAME sourcereadertest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
ecm_add_test(xdgsandboxtest.cpp
    TEST_NAME xdgsandboxtest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
ecm_add_test(activitiesinfotest.cpp ../app/data/activitiesinfo.cpp
    TEST_NAME activitiesinfotest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::DBus
)
target_include_directories(activitiesinfotest PRIVATE ${CMAKE_SOURCE_DIR}/app/data)

ecm_add_test(activitystatescachetest.cpp ../app/data/activitiesinfo.cpp
    TEST_NAME activitystatescachetest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::DBus
)
target_include_directories(activitystatescachetest PRIVATE ${CMAKE_SOURCE_DIR}/app/data)

ecm_add_test(syncedlaunchersclienttest.cpp ../app/layouts/syncedlaunchers.cpp
    TEST_NAME syncedlaunchersclienttest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Qt6::Quick
)
target_include_directories(syncedlaunchersclienttest PRIVATE ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(syncedlaunchersclienttest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(layershellmappingtest.cpp ../app/wm/waylandlayershell.cpp
    TEST_NAME layershellmappingtest
    LINK_LIBRARIES Qt6::Test Qt6::Gui LayerShellQt::Interface Plasma::Plasma
)
target_include_directories(layershellmappingtest PRIVATE ${CMAKE_BINARY_DIR}/app)

ecm_add_test(windowinfowraptest.cpp ../app/wm/windowinfowrap.cpp
    TEST_NAME windowinfowraptest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Plasma::Plasma
)
target_include_directories(windowinfowraptest PRIVATE ${CMAKE_BINARY_DIR}/app)

ecm_add_test(windowindextest.cpp ../app/wm/windowinfowrap.cpp
    TEST_NAME windowindextest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Plasma::Plasma
)
target_include_directories(windowindextest PRIVATE ${CMAKE_BINARY_DIR}/app)

ecm_add_test(windowtrackingpredicatestest.cpp ../app/wm/windowinfowrap.cpp
    TEST_NAME windowtrackingpredicatestest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Plasma::Plasma)
target_include_directories(windowtrackingpredicatestest PRIVATE ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(windowtrackingpredicatestest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# windowgeometrypredicates.h is the header-only panel/window geometry classifier
# extracted out of AbstractWindowInterface; the test just includes it.
ecm_add_test(windowgeometrypredicatestest.cpp
    TEST_NAME windowgeometrypredicatestest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui)
target_include_directories(windowgeometrypredicatestest PRIVATE ${CMAKE_SOURCE_DIR}/app)
set_tests_properties(windowgeometrypredicatestest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(extraviewhintstest.cpp
    TEST_NAME extraviewhintstest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Plasma::Plasma)
target_include_directories(extraviewhintstest PRIVATE ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(extraviewhintstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(viewwindowscantest.cpp
    TEST_NAME viewwindowscantest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Plasma::Plasma)
target_include_directories(viewwindowscantest PRIVATE ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(viewwindowscantest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(visibilityrevealtest.cpp
    TEST_NAME visibilityrevealtest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Plasma::Plasma Plasma::PlasmaQuick
)
target_include_directories(visibilityrevealtest PRIVATE ${CMAKE_BINARY_DIR}/app)

# tasksmodel.cpp and indicator/indicatorinfo.cpp are both self-contained
# QObject/model classes (no Corona/View graph), so link them directly.
ecm_add_test(viewmodelstest.cpp
    ${CMAKE_SOURCE_DIR}/app/view/tasksmodel.cpp
    ${CMAKE_SOURCE_DIR}/app/view/indicator/indicatorinfo.cpp
    TEST_NAME viewmodelstest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick
        Plasma::Plasma Plasma::PlasmaQuick KF6::Svg KF6::Package
)
target_include_directories(viewmodelstest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/view ${CMAKE_BINARY_DIR}/app)
# It builds real Plasma::Applet objects, with the same KActivities side effect.
set_tests_properties(viewmodelstest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_NO_SESSION_BUS}")

set_source_files_properties(
    ${CMAKE_BINARY_DIR}/app/qwayland-kde-primary-output-v1.cpp
    ${CMAKE_BINARY_DIR}/app/wayland-kde-primary-output-v1-protocol.c
    PROPERTIES GENERATED TRUE)
# Both ScreenPool implementations are self-contained: their headers pull in only
# data/screendata.h and primaryoutputwatcher.h, not the Corona/View graph, so the
# real production sources link directly. The generated qwayland header lives in
# ${CMAKE_BINARY_DIR}/app, so that build dir must dependency-build first.
ecm_add_test(screenpooltest.cpp
    ${CMAKE_SOURCE_DIR}/app/screenpool.cpp
    ${CMAKE_SOURCE_DIR}/app/plasma/extended/screenpool.cpp
    ${CMAKE_SOURCE_DIR}/app/primaryoutputwatcher.cpp
    ${CMAKE_BINARY_DIR}/app/qwayland-kde-primary-output-v1.cpp
    ${CMAKE_BINARY_DIR}/app/wayland-kde-primary-output-v1-protocol.c
    ${CMAKE_SOURCE_DIR}/app/data/genericdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/activitydata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/appletdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutcolordata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layouticondata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/errorinformationdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/errordata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/generictable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/viewdata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/screendata.cpp
    ${CMAKE_SOURCE_DIR}/app/data/viewstable.cpp
    ${CMAKE_SOURCE_DIR}/app/data/layoutstable.cpp
    ${CMAKE_SOURCE_DIR}/app/tools/commontools.cpp
    TEST_NAME screenpooltest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::WaylandClient
        KF6::ConfigCore KF6::CoreAddons KF6::I18n KF6::WindowSystem
        Plasma::Plasma Plasma::KWaylandClient Wayland::Client
)
# screenpooltest compiles the generated Wayland protocol sources itself rather than
# linking the app objects, so it still needs the target that generates them ordered
# before it.
add_dependencies(screenpooltest lattedock-objs)

target_include_directories(screenpooltest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/data ${CMAKE_BINARY_DIR}/app)
set_tests_properties(screenpooltest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The Plasma-extended pool with no monitor attached: qGuiApp->primaryScreen() is null.
ecm_add_test(plasmascreenpoolnoscreenstest.cpp
    ${CMAKE_SOURCE_DIR}/app/plasma/extended/screenpool.cpp
    ${CMAKE_SOURCE_DIR}/app/primaryoutputwatcher.cpp
    ${CMAKE_BINARY_DIR}/app/qwayland-kde-primary-output-v1.cpp
    ${CMAKE_BINARY_DIR}/app/wayland-kde-primary-output-v1-protocol.c
    ${CMAKE_SOURCE_DIR}/app/tools/commontools.cpp
    TEST_NAME plasmascreenpoolnoscreenstest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::WaylandClient
        KF6::ConfigCore KF6::CoreAddons KF6::I18n KF6::WindowSystem
        Plasma::Plasma Plasma::KWaylandClient Wayland::Client
)
add_dependencies(plasmascreenpoolnoscreenstest lattedock-objs)
target_include_directories(plasmascreenpoolnoscreenstest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(plasmascreenpoolnoscreenstest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_CURRENT_SOURCE_DIR}/offscreen-no-screens.json;${LATTE_NO_SESSION_BUS}")

qt_wrap_cpp(coretypesenumtest_MOC_SRCS ${CMAKE_BINARY_DIR}/app/coretypes.h)
ecm_add_test(coretypesenumtest.cpp ${coretypesenumtest_MOC_SRCS}
    TEST_NAME coretypesenumtest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
target_include_directories(coretypesenumtest PRIVATE ${CMAKE_BINARY_DIR}/app)

ecm_add_test(appletzoomsizetest.cpp
    TEST_NAME appletzoomsizetest
    LINK_LIBRARIES Qt6::Test Qt6::Qml Qt6::Gui
)

ecm_add_test(panelbackgroundtest.cpp
    TEST_NAME panelbackgroundtest
    LINK_LIBRARIES Qt6::Test Qt6::Qml Qt6::Gui
)
# panelbackgroundscan.cpp is the pure pixel-loop math extracted from PanelBackground.
# Its header reaches only Qt, so the real source links directly with no KSvg/Plasma graph.
ecm_add_test(panelbackgroundscantest.cpp ${CMAKE_SOURCE_DIR}/app/plasma/extended/panelbackgroundscan.cpp
    TEST_NAME panelbackgroundscantest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui)
target_include_directories(panelbackgroundscantest PRIVATE ${CMAKE_SOURCE_DIR}/app/plasma/extended)

# cornerregionsscan.cpp is the rounded-corner region scan extracted from Theme::cornersMask.
# Painting needs a QGuiApplication, so it runs offscreen.
ecm_add_test(cornerregionsscantest.cpp ${CMAKE_SOURCE_DIR}/app/plasma/extended/cornerregionsscan.cpp
    TEST_NAME cornerregionsscantest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui)
target_include_directories(cornerregionsscantest PRIVATE ${CMAKE_SOURCE_DIR}/app/plasma/extended)
set_tests_properties(cornerregionsscantest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# backgroundimageinfo.cpp is the pure tiling/brightness maths extracted out of
# BackgroundCache; direct-link it plus commontools (for colorBrightness).
ecm_add_test(backgroundimageinfotest.cpp
    ${CMAKE_SOURCE_DIR}/app/plasma/extended/backgroundimageinfo.cpp
    ${CMAKE_SOURCE_DIR}/app/tools/commontools.cpp
    TEST_NAME backgroundimageinfotest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Plasma::Plasma)
target_include_directories(backgroundimageinfotest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/plasma/extended)
set_tests_properties(backgroundimageinfotest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(configcontrolstest.cpp
    TEST_NAME configcontrolstest
    LINK_LIBRARIES Qt6::Test Qt6::Qml Qt6::Gui
)
ecm_add_test(contextmenudefaulttest.cpp
    TEST_NAME contextmenudefaulttest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Plasma::Plasma
)
target_compile_definitions(contextmenudefaulttest PRIVATE
    LATTE_CONTEXTMENU_PLUGIN="${CMAKE_BINARY_DIR}/bin/org.kde.latte.contextmenu.so")

ecm_add_test(editmodehandleactiontest.cpp
    TEST_NAME editmodehandleactiontest
    LINK_LIBRARIES Qt6::Test Qt6::Gui
)
qt_wrap_cpp(appletremovaltest_TYPES_MOC ${CMAKE_BINARY_DIR}/containment/plugin/lattetypes.h)
ecm_add_test(appletremovaltest.cpp
    ${CMAKE_SOURCE_DIR}/containment/plugin/layoutmanager.cpp
    ${appletremovaltest_TYPES_MOC}
    TEST_NAME appletremovaltest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Qt6::DBus Qt6::Qml Qt6::Quick Plasma::Plasma Plasma::PlasmaQuick KF6::ConfigQml
)
target_include_directories(appletremovaltest PRIVATE
    ${CMAKE_SOURCE_DIR}/containment/plugin
    ${CMAKE_BINARY_DIR}/containment)
# The test builds a real Containment, whose KActivities::Info would start kactivitymanagerd.
set_tests_properties(appletremovaltest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_NO_SESSION_BUS}")

# plasmascreenid.h is the boundary between Latte's signed screen ids and libplasma's
# unsigned ones. Header-only; the Containment check needs a real Plasma::Corona.
ecm_add_test(plasmascreenidtest.cpp
    TEST_NAME plasmascreenidtest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Qt6::DBus KF6::ConfigCore Plasma::Plasma
)
target_include_directories(plasmascreenidtest PRIVATE
    ${CMAKE_SOURCE_DIR}/app)
# The test builds a real Containment, whose KActivities::Info would start kactivitymanagerd.
set_tests_properties(plasmascreenidtest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_NO_SESSION_BUS}")

# qmlobjectloader.cpp loads a QML file into its own context on a shared engine. It only
# needs Qt, KLocalizedQmlContext and PlasmaQuick's global engine, so the real source links
# directly with no Corona/View graph.
ecm_add_test(qmlobjectloadertest.cpp ${CMAKE_SOURCE_DIR}/app/qmlobjectloader.cpp
    TEST_NAME qmlobjectloadertest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Qt6::Qml Qt6::Quick KF6::I18nQml Plasma::PlasmaQuick
)
target_include_directories(qmlobjectloadertest PRIVATE
    ${CMAKE_SOURCE_DIR}/app)
set_tests_properties(qmlobjectloadertest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

qt_wrap_cpp(layoutmanagertest_TYPES_MOC ${CMAKE_BINARY_DIR}/containment/plugin/lattetypes.h)
ecm_add_test(layoutmanagertest.cpp
    ${CMAKE_SOURCE_DIR}/containment/plugin/layoutmanager.cpp
    ${layoutmanagertest_TYPES_MOC}
    TEST_NAME layoutmanagertest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Qt6::Qml Qt6::Quick Plasma::Plasma Plasma::PlasmaQuick KF6::ConfigQml
)
target_include_directories(layoutmanagertest PRIVATE
    ${CMAKE_SOURCE_DIR}/containment/plugin
    ${CMAKE_BINARY_DIR}/containment)
set_tests_properties(layoutmanagertest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")


ecm_add_test(validviewsmapbuildertest.cpp
    ${CMAKE_SOURCE_DIR}/app/layout/validviewsmapbuilder.cpp
    TEST_NAME validviewsmapbuildertest
    LINK_LIBRARIES Qt6::Test Qt6::Core Plasma::Plasma
)
target_include_directories(validviewsmapbuildertest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(validviewsmapbuildertest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(viewsyncplantest.cpp ${CMAKE_SOURCE_DIR}/app/layout/viewsyncplan.cpp
    TEST_NAME viewsyncplantest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
target_include_directories(viewsyncplantest PRIVATE ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(viewsyncplantest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(addviewdecisiontest.cpp ${CMAKE_SOURCE_DIR}/app/layout/addviewdecision.cpp
    TEST_NAME addviewdecisiontest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
target_include_directories(addviewdecisiontest PRIVATE ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(addviewdecisiontest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(viewcontainertransitiontest.cpp
    TEST_NAME viewcontainertransitiontest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
target_include_directories(viewcontainertransitiontest PRIVATE ${CMAKE_SOURCE_DIR}/app)
set_tests_properties(viewcontainertransitiontest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(activitysetalgebratest.cpp
    TEST_NAME activitysetalgebratest
    LINK_LIBRARIES Qt6::Test Qt6::Core
)
target_include_directories(activitysetalgebratest PRIVATE ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(activitysetalgebratest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(qmlinvoketest.cpp
    TEST_NAME qmlinvoketest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Qml
)
target_include_directories(qmlinvoketest PRIVATE ${CMAKE_SOURCE_DIR}/app)

ecm_add_test(itemhittest.cpp
    TEST_NAME itemhittest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Quick
)
target_include_directories(itemhittest PRIVATE ${CMAKE_SOURCE_DIR}/app)
set_tests_properties(itemhittest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(settingsnameutilstest.cpp
    TEST_NAME settingsnameutilstest
    LINK_LIBRARIES Qt6::Test Qt6::Core)
target_include_directories(settingsnameutilstest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/settings ${CMAKE_BINARY_DIR}/app)
set_tests_properties(settingsnameutilstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(iconsourceclassifiertest.cpp
    TEST_NAME iconsourceclassifiertest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui)
target_include_directories(iconsourceclassifiertest PRIVATE ${CMAKE_SOURCE_DIR}/declarativeimports/core)
set_tests_properties(iconsourceclassifiertest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

ecm_add_test(coverage/selftest/covselftest.cpp coverage/selftest/covself.cpp
    TEST_NAME covselftest
    LINK_LIBRARIES Qt6::Test
)

ecm_add_test(shortcutstest.cpp
    ${CMAKE_SOURCE_DIR}/app/shortcuts/shortcutstracker.cpp
    ${CMAKE_SOURCE_DIR}/app/shortcuts/modifiertracker.cpp
    ${CMAKE_SOURCE_DIR}/app/tools/commontools.cpp
    TEST_NAME shortcutstest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui
        KF6::ConfigCore KF6::CoreAddons KF6::GuiAddons KF6::GlobalAccel
)
target_include_directories(shortcutstest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/shortcuts ${CMAKE_BINARY_DIR}/app)
set_tests_properties(shortcutstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# UniversalSettings only casts its parent to Latte::Corona (null here) but that
# qobject_cast odr-uses Corona's metaobject, which drags in the whole application
# object graph. Rather than recompile half the app, link the real production
# objects the latte-dock executable already built (everything except main.cpp),
# and drive them through the header. This is a genuine real-link against the
# shipped universalsettings.cpp.o.

ecm_add_test(universalsettingstest.cpp
    TEST_NAME universalsettingstest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        Wayland::Client
)
# Pull in the prebuilt application objects (minus main) as a link dependency so the
# test rebuilds whenever they change, and so the test only links after the app does.
target_link_libraries(universalsettingstest lattedock-objs)
target_include_directories(universalsettingstest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/settings ${CMAKE_BINARY_DIR}/app)
# The kwin_ setters ask KWin to re-read its config; an unreachable bus address keeps
# that call from reaching the live compositor while the test drives them.
set_tests_properties(universalsettingstest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_NO_SESSION_BUS}")

# CoronaEngine drags in the whole application object graph, so it links the same
# prebuilt objects (minus main.cpp) and builds a real engine headlessly to drive
# its available-screen geometry against a fake IScreenInfo.
ecm_add_test(coronaenginegeometrytest.cpp
    TEST_NAME coronaenginegeometrytest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        Wayland::Client
)
target_link_libraries(coronaenginegeometrytest lattedock-objs)
target_include_directories(coronaenginegeometrytest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(coronaenginegeometrytest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# storage.cpp pulls in Corona/View/Importer/Manager through its includes, so the
# same prebuilt-objects trick as universalsettingstest links the real compiled
# Storage::self() (minus main.cpp) and drives its file/KConfigGroup methods.
ecm_add_test(storagetest.cpp
    TEST_NAME storagetest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        Wayland::Client
)
target_link_libraries(storagetest lattedock-objs)
target_include_directories(storagetest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/layouts ${CMAKE_BINARY_DIR}/app)
set_tests_properties(storagetest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# genericlayout.cpp reaches Corona/View/Importer through its includes, so the same
# prebuilt-objects trick as storagetest links the real compiled layout. A CentralLayout
# built from an empty file path stays inert, so this needs neither a Corona nor the
# staged shell package -- no fixture, unlike layoutssynchronizertest.
ecm_add_test(genericlayouttest.cpp
    TEST_NAME genericlayouttest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        Wayland::Client
)
target_link_libraries(genericlayouttest lattedock-objs)
target_include_directories(genericlayouttest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(genericlayouttest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# A file-backed CentralLayout with no Corona is enough to exercise its settings
# persistence: the setters only assign and emit, and the Corona-dependent handlers are
# wired in initCorona(), which the test never calls. Same prebuilt-objects link as
# genericlayouttest.
ecm_add_test(centrallayouttest.cpp
    TEST_NAME centrallayouttest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        Wayland::Client
)
target_link_libraries(centrallayouttest lattedock-objs)
target_include_directories(centrallayouttest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(centrallayouttest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# tasktools.cpp / schemecolors.cpp are linked from the whole app object graph, so the
# prebuilt-objects trick links the real
# compiled wm/tasktools.cpp.o and wm/schemecolors.cpp.o (minus main.cpp) and drives
# them through the headers. Genuine real-link against the shipped objects.
ecm_add_test(wmtoolstest.cpp
    TEST_NAME wmtoolstest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(wmtoolstest lattedock-objs)
target_include_directories(wmtoolstest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/wm ${CMAKE_BINARY_DIR}/app)
set_tests_properties(wmtoolstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# schemesmodel.cpp pulls in the whole app object graph through importer.cpp ->
# lattecorona.h, so the prebuilt-objects trick links the real compiled
# settings/detailsdialog/schemesmodel.cpp.o + wm/schemecolors.cpp.o +
# layouts/importer.cpp.o (minus main.cpp) and drives them through the headers.
# Genuine real-link against the shipped objects.
ecm_add_test(schemesmodeltest.cpp
    TEST_NAME schemesmodeltest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(schemesmodeltest lattedock-objs)
target_include_directories(schemesmodeltest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/settings ${CMAKE_BINARY_DIR}/app)
set_tests_properties(schemesmodeltest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# plasma/extended/theme.cpp includes lattecorona.h, so it uses the same prebuilt-objects
# real-link and drives the real Theme over a temp XDG tree to pin its KDirWatch bookkeeping.
ecm_add_test(plasmathemewatchtest.cpp
    TEST_NAME plasmathemewatchtest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(plasmathemewatchtest lattedock-objs)
target_include_directories(plasmathemewatchtest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/plasma/extended ${CMAKE_BINARY_DIR}/app)
set_tests_properties(plasmathemewatchtest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# colorsmodel.cpp's header includes lattecorona.h, so it uses the same
# prebuilt-objects real-link and drives the model through its corona-free
# constructor. Qt6::Widgets is on the list because the negative-row case is
# pinned through a real QComboBox, which is how the defect reaches data().
ecm_add_test(colorsmodeltest.cpp
    TEST_NAME colorsmodeltest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets KF6::WidgetsAddons Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(colorsmodeltest lattedock-objs)
target_include_directories(colorsmodeltest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/settings/detailsdialog ${CMAKE_BINARY_DIR}/app)
set_tests_properties(colorsmodeltest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# importer.cpp pulls in lattecorona.h (the full app object graph) through its
# includes, so the prebuilt-objects trick links the real compiled
# layouts/importer.cpp.o (minus main.cpp) and drives its static parser/path
# helpers through the header. Genuine real-link against the shipped object.
ecm_add_test(importerlogictest.cpp
    TEST_NAME importerlogictest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(importerlogictest lattedock-objs)
target_include_directories(importerlogictest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/layouts ${CMAKE_BINARY_DIR}/app)
set_tests_properties(importerlogictest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# factory.cpp includes layouts/importer.h, dragging in the Corona graph, so it uses
# the same prebuilt-objects real-link and builds a real Factory over a temp XDG tree.
ecm_add_test(indicatorfactorytest.cpp
    TEST_NAME indicatorfactorytest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets KF6::WidgetsAddons Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(indicatorfactorytest lattedock-objs)
target_include_directories(indicatorfactorytest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/indicator ${CMAKE_BINARY_DIR}/app)
set_tests_properties(indicatorfactorytest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Drives the settings window's indicator page cache with a real Factory over a temp
# XDG tree and real QmlObjectLoader pages, through the prebuilt application objects.
# QML_DISABLE_DISK_CACHE keeps a same-second rewrite of config.qml from being answered
# by an on-disk compiled unit.
ecm_add_test(indicatoruimanagertest.cpp
    TEST_NAME indicatoruimanagertest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets KF6::WidgetsAddons Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(indicatoruimanagertest lattedock-objs)
target_include_directories(indicatoruimanagertest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/view/settings ${CMAKE_BINARY_DIR}/app)
set_tests_properties(indicatoruimanagertest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QML_DISABLE_DISK_CACHE=1")

# lastactivewindow.cpp's header pulls in the tracker graph and its .cpp includes
# view/view.h -> the full Corona object graph, so the prebuilt-objects trick links
# the real compiled wm/tracker/*.cpp.o (minus main.cpp) and drives the real
# LastActiveWindow through a minimal concrete AbstractWindowInterface.
ecm_add_test(lastactivewindowtest.cpp
    TEST_NAME lastactivewindowtest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(lastactivewindowtest lattedock-objs)
target_include_directories(lastactivewindowtest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/wm ${CMAKE_BINARY_DIR}/app)
set_tests_properties(lastactivewindowtest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# layoutsmodel.cpp's header pulls in lattecorona.h (the full app object graph),
# so the prebuilt-objects trick links the real compiled layoutsmodel.cpp.o (minus
# main.cpp) and drives the model through its header.
# The Corona-backed tests below construct a real Latte::Corona, which resolves the shell package
# through KPackage; with nothing installed they fail on a null layouts manager, which reads
# like a code bug and is not. Stage the install once as a ctest fixture instead of making
# every caller export XDG_DATA_DIRS by hand.
#
# The stage has to sit outside both the temp dir and $HOME. Data::Layout::isSystemTemplate()
# rejects any id under QDir::tempPath() or QDir::homePath(), so staging into either one
# reclassifies every shipped template as a user template and the template lookups go false.
string(MD5 _latte_stage_id "${CMAKE_BINARY_DIR}")
set(LATTE_SHELL_STAGE "/var/tmp/latte-shellstage-${_latte_stage_id}" CACHE PATH
    "Where the shell package is staged for the tests that need a resolvable install")
set(LATTE_SHELL_STAGE_ENV "XDG_DATA_DIRS=${LATTE_SHELL_STAGE}/usr/share:/usr/share")

# An aborted run -- Ctrl-C, --stop-on-failure -- leaves the stage on disk, and installing over
# a leftover keeps files that have since been deleted from the tree. That is how a removed QML
# file goes on being compiled by the gates below, and it is what those gates used to avoid by
# each installing to a scratch dir and swapping it in. Reset first and they no longer have to.
add_test(NAME shellpackagestagereset COMMAND ${CMAKE_COMMAND} -E rm -rf ${LATTE_SHELL_STAGE})
set_tests_properties(shellpackagestagereset PROPERTIES FIXTURES_SETUP shellpackage)

add_test(NAME shellpackagestage COMMAND ${CMAKE_COMMAND} --install ${CMAKE_BINARY_DIR})
set_tests_properties(shellpackagestage PROPERTIES
    ENVIRONMENT "DESTDIR=${LATTE_SHELL_STAGE}"
    FIXTURES_SETUP shellpackage
    DEPENDS shellpackagestagereset)

add_test(NAME shellpackagestageclean COMMAND ${CMAKE_COMMAND} -E rm -rf ${LATTE_SHELL_STAGE})
set_tests_properties(shellpackagestageclean PROPERTIES FIXTURES_CLEANUP shellpackage)

ecm_add_test(layoutsmodeltest.cpp
    TEST_NAME layoutsmodeltest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(layoutsmodeltest lattedock-objs)
target_include_directories(layoutsmodeltest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/settings
    ${CMAKE_SOURCE_DIR}/app/settings/settingsdialog ${CMAKE_BINARY_DIR}/app)
set_tests_properties(layoutsmodeltest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_SHELL_STAGE_ENV};${LATTE_NO_SESSION_BUS}"
    FIXTURES_REQUIRED shellpackage)

# Layouts::Manager's header drags in lattecorona.h, so the prebuilt-objects
# trick links the real manager.cpp.o (minus main.cpp) and drives it through a
# real headless Corona.
ecm_add_test(layoutsmanagertest.cpp
    TEST_NAME layoutsmanagertest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(layoutsmanagertest lattedock-objs)
target_include_directories(layoutsmanagertest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(layoutsmanagertest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_SHELL_STAGE_ENV};${LATTE_NO_SESSION_BUS}"
    FIXTURES_REQUIRED shellpackage)

# The Corona overrides libplasma calls with unsigned screen ids; driven through a headless
# Corona with the signals they emit read back through spies.
ecm_add_test(coronascreenidboundarytest.cpp
    TEST_NAME coronascreenidboundarytest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(coronascreenidboundarytest lattedock-objs)
target_include_directories(coronascreenidboundarytest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(coronascreenidboundarytest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_SHELL_STAGE_ENV};${LATTE_NO_SESSION_BUS}"
    FIXTURES_REQUIRED shellpackage)

# A real View on the offscreen platform: the containment's screen after the view is given one,
# a resize before the view has loaded its QML, and which screen's geometry changes the
# positioner forwards.
ecm_add_test(viewcontainmentscreentest.cpp
    TEST_NAME viewcontainmentscreentest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(viewcontainmentscreentest lattedock-objs)
target_include_directories(viewcontainmentscreentest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(viewcontainmentscreentest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_CURRENT_SOURCE_DIR}/offscreen-two-screens.json;${LATTE_SHELL_STAGE_ENV};${LATTE_NO_SESSION_BUS}"
    FIXTURES_REQUIRED shellpackage)

# GenericLayout::addView against a recording view factory in a headless Corona, with two
# offscreen screens for the cases that place a view on a screen other than the primary.
ecm_add_test(genericlayoutaddviewtest.cpp
    TEST_NAME genericlayoutaddviewtest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(genericlayoutaddviewtest lattedock-objs)
target_include_directories(genericlayoutaddviewtest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(genericlayoutaddviewtest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen:configfile=${CMAKE_CURRENT_SOURCE_DIR}/offscreen-two-screens.json;${LATTE_SHELL_STAGE_ENV};${LATTE_NO_SESSION_BUS}"
    FIXTURES_REQUIRED shellpackage)

# Storage::importLayoutFile creates containments in a real corona, so the prebuilt-objects
# trick links storage.cpp.o (minus main.cpp) and drives it through a headless Corona with
# the staged shell package, which supplies the Latte containment plugin. It also covers
# writing an attached layout's containments back to its file.
ecm_add_test(storageimporttest.cpp
    TEST_NAME storageimporttest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(storageimporttest lattedock-objs)
target_include_directories(storageimporttest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(storageimporttest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_SHELL_STAGE_ENV};${LATTE_NO_SESSION_BUS}"
    FIXTURES_REQUIRED shellpackage)

# Templates::Manager's header pulls in lattecorona.h; the prebuilt-objects trick
# links the real templatesmanager.cpp.o (minus main.cpp) and drives it against a
# real headless Corona so init() can scan the shipped shell-package templates.
ecm_add_test(templatesmanagertest.cpp
    TEST_NAME templatesmanagertest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(templatesmanagertest lattedock-objs)
target_include_directories(templatesmanagertest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(templatesmanagertest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_SHELL_STAGE_ENV};${LATTE_NO_SESSION_BUS}"
    FIXTURES_REQUIRED shellpackage)

ecm_add_test(templatenamelocaletest.cpp
    TEST_NAME templatenamelocaletest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(templatenamelocaletest lattedock-objs)
target_include_directories(templatenamelocaletest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(templatenamelocaletest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_SHELL_STAGE_ENV};${LATTE_NO_SESSION_BUS}"
    FIXTURES_REQUIRED shellpackage)

# Synchronizer's header pulls in lattecorona.h; the prebuilt-objects trick links
# the real synchronizer.cpp.o (minus main.cpp) and drives it against a real
# headless Corona, injecting the passive layouts table via setLayoutsTable().
ecm_add_test(layoutssynchronizertest.cpp
    TEST_NAME layoutssynchronizertest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(layoutssynchronizertest lattedock-objs)
target_include_directories(layoutssynchronizertest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(layoutssynchronizertest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_SHELL_STAGE_ENV};${LATTE_NO_SESSION_BUS}"
    FIXTURES_REQUIRED shellpackage)

# viewsmodel.cpp's header pulls in lattecorona.h (the full app object graph), so
# the prebuilt-objects trick links the real compiled viewsmodel.cpp.o (minus
# main.cpp) and drives the model through its header.
ecm_add_test(viewsmodeltest.cpp
    TEST_NAME viewsmodeltest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus Qt6::Network
        Plasma::Activities KF6::Archive KF6::CoreAddons KF6::Crash KF6::DBusAddons
        KF6::ConfigQml KF6::ConfigCore KF6::GuiAddons KF6::GlobalAccel KF6::I18n
        KF6::IconThemes KF6::IconWidgets KF6::KIOWidgets KF6::Notifications
        KF6::NewStuffWidgets Plasma::Plasma KF6::Svg KF6::Package Plasma::PlasmaQuick
        Plasma::KWaylandClient LayerShellQt::Interface KF6::XmlGui KF6::WindowSystem
        KF6::Service Wayland::Client
)
target_link_libraries(viewsmodeltest lattedock-objs)
target_include_directories(viewsmodeltest PRIVATE
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_SOURCE_DIR}/app/settings
    ${CMAKE_SOURCE_DIR}/app/settings/viewsdialog ${CMAKE_BINARY_DIR}/app)
set_tests_properties(viewsmodeltest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_SHELL_STAGE_ENV};${LATTE_NO_SESSION_BUS}"
    FIXTURES_REQUIRED shellpackage)

ecm_add_test(smartlauncheritemtest.cpp
    ${CMAKE_SOURCE_DIR}/plasmoid/plugin/smartlauncheritem.cpp
    ${CMAKE_SOURCE_DIR}/plasmoid/plugin/smartlauncherbackend.cpp
    TEST_NAME smartlauncheritemtest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::DBus KF6::Service KF6::ConfigCore PW::LibNotificationManager
)
target_include_directories(smartlauncheritemtest PRIVATE ${CMAKE_SOURCE_DIR}/plasmoid/plugin)

# Constructing a SmartLauncher::Item builds the process-wide Backend, which
# registers com.canonical.Unity and subscribes to the wildcard Update signal. On a
# real bus that is the developer's session, reacting to live Unity traffic.
set_tests_properties(smartlauncheritemtest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_NO_SESSION_BUS}")

set(tasksbackendtest_SRCS tasksbackendtest.cpp ${CMAKE_SOURCE_DIR}/plasmoid/plugin/backend.cpp)
kconfig_add_kcfg_files(tasksbackendtest_SRCS ${CMAKE_SOURCE_DIR}/plasmoid/plugin/kactivitymanagerd_plugins_settings.kcfgc)
ecm_add_test(${tasksbackendtest_SRCS}
    TEST_NAME tasksbackendtest
    LINK_LIBRARIES Qt6::Test Qt6::Gui Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::DBus
        Plasma::Activities Plasma::ActivitiesStats KSysGuard::ProcessCore
        KF6::Service KF6::ConfigCore KF6::ConfigGui KF6::I18n
        KF6::KIOCore KF6::KIOGui KF6::KIOFileWidgets KF6::Notifications KF6::WindowSystem
)
target_include_directories(tasksbackendtest PRIVATE ${CMAKE_SOURCE_DIR}/plasmoid/plugin ${CMAKE_CURRENT_BINARY_DIR})
# Backend's constructor watches org.kde.KWin.Effect.WindowView1 and asks the bus whether it
# is registered, and its hover and window-view calls go straight to KWin. On a reachable
# bus that is the developer's compositor.
set_tests_properties(tasksbackendtest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_NO_SESSION_BUS}")

# These start a QGuiApplication without choosing a platform: with a display in the
# environment they connect to the live session, without one they abort.
foreach(_offscreen_test
        settingsmodelstest screengeometrycalculatortest layershellmappingtest
        windowinfowraptest visibilityrevealtest appletzoomsizetest panelbackgroundtest
        configcontrolstest contextmenudefaulttest editmodehandleactiontest)
    set_tests_properties(${_offscreen_test} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()

# alternativescreateapplettest starts a GUI application too. Where libplasma has no plasmoid
# module to import, it builds a Containment, whose KActivities::Info would start
# kactivitymanagerd on the session bus.
set_tests_properties(alternativescreateapplettest PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;${LATTE_NO_SESSION_BUS}")

# libplasma ships org.kde.plasma.plasmoid and org.kde.plasma.configuration as on-disk QML
# modules only from 6.5 on. Before that it registers both from C++ once a shell is running,
# so the stock qmltestrunner cannot import them. Probe for the capability, not the version:
# check whether the module's qmldir is in the directory the gates import Qt's modules from.
# The scripts take that directory from LATTE_QT_QML_DIR, set below from the same
# QT_INSTALL_QML the probe reads, so the probe and the gates cannot disagree about where a
# module is. Where one is missing the gates run under tests/plasmaqmlrunner, which is
# qmltestrunner plus a call into libplasma's own registration. The scripts take their runner
# from QMLTESTRUNNER.
include(ECMQueryQt)
ecm_query_qt(LATTE_QT_QML_DIR QT_INSTALL_QML)
function(latte_check_qml_module uri result)
    string(REPLACE "." "/" _rel "${uri}")
    set(_found FALSE)
    if(EXISTS "${LATTE_QT_QML_DIR}/${_rel}/qmldir")
        set(_found TRUE)
    endif()
    message(STATUS "QML module ${uri} on disk: ${_found}")
    set(${result} ${_found} PARENT_SCOPE)
endfunction()
latte_check_qml_module(org.kde.plasma.plasmoid HAVE_PLASMOID_QML_MODULE)
latte_check_qml_module(org.kde.plasma.configuration HAVE_PLASMA_CONFIGURATION_QML_MODULE)

# A Containment built in the runner's setup creates a KActivities::Info, which would start
# kactivitymanagerd on the session bus; the dead bus keeps the gates off it.
set(LATTE_QML_GATE_ENV "STAGE=${LATTE_SHELL_STAGE}" "LATTE_QT_QML_DIR=${LATTE_QT_QML_DIR}"
    "${LATTE_NO_SESSION_BUS}")
if(NOT HAVE_PLASMOID_QML_MODULE OR NOT HAVE_PLASMA_CONFIGURATION_QML_MODULE)
    add_subdirectory(plasmaqmlrunner)
    list(APPEND LATTE_QML_GATE_ENV "QMLTESTRUNNER=$<TARGET_FILE:latteqmltestrunner>")
endif()

# Headless QML compile gate: compiles every shell/containment/plasmoid QML in the
# real engine (offscreen) so removed-type / removed-property errors in lazy,
# interaction-only components are caught without a live session. It reads the
# shellpackage stage instead of installing one of its own, and refuses to start
# without it. It assumes the in-tree build environment (qmltestrunner), matching
# how the rest of the suite is built and run.
add_test(NAME qmlloadcompile COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/manual/qml_load_compile.sh)
set_tests_properties(qmlloadcompile PROPERTIES
    ENVIRONMENT "${LATTE_QML_GATE_ENV}"
    FIXTURES_REQUIRED shellpackage
    TIMEOUT 300)

# Honest-coverage lint for the package tests: bans entry-tick banking, assertion-free
# test bodies, error-swallowing catches and hardcoded stage paths. It was only ever a
# reviewer aid; wiring it here makes those rules a gate.
add_test(NAME lintpkgtests
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/coverage/lint_pkg_tests.py
            --dir ${CMAKE_CURRENT_SOURCE_DIR}/qml/pkg)

# The coverage scripts' own tests. They only count if a plain ctest runs them, so this is
# registered unconditionally: with no pytest installed the entry fails rather than skips.
# Bytecode and the pytest cache are switched off because the tests sit in the source tree,
# and plugin autoloading is off so a site-installed plugin cannot reach the display or session.
add_test(NAME coveragepytests
    COMMAND python3 -m pytest -q -p no:cacheprovider
            ${CMAKE_CURRENT_SOURCE_DIR}/coverage/pytests)
set_tests_properties(coveragepytests PROPERTIES
    ENVIRONMENT "PYTHONDONTWRITEBYTECODE=1;PYTEST_DISABLE_PLUGIN_AUTOLOAD=1"
    TIMEOUT 120)

# The package-level QML suite: builds real shell/containment/plasmoid components out of
# the shellpackage stage rather than installing another copy of the tree. It drops its
# Stage singleton into that stage; no other gate searches that path, so none of them see it.
add_test(NAME qmlpkg COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/manual/qml_pkg_test.sh)
set_tests_properties(qmlpkg PROPERTIES
    ENVIRONMENT "${LATTE_QML_GATE_ENV}"
    FIXTURES_REQUIRED shellpackage
    TIMEOUT 300)

# Headless interaction tests (Qt Quick Test): instantiate self-contained Latte
# controls offscreen and synthesize real clicks to assert behavior. New cases go
# in tests/qml/tst_*.qml. Reads the shellpackage stage like the compile gate above.
add_test(NAME qmlinteraction COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/manual/qml_interaction_test.sh)
set_tests_properties(qmlinteraction PROPERTIES
    ENVIRONMENT "${LATTE_QML_GATE_ENV}"
    FIXTURES_REQUIRED shellpackage
    TIMEOUT 300)

ecm_add_test(viewedgestest.cpp ${CMAKE_SOURCE_DIR}/app/layout/viewedges.cpp
    TEST_NAME viewedgestest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui Plasma::Plasma
)
target_include_directories(viewedgestest PRIVATE ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)
set_tests_properties(viewedgestest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# panelshadows.cpp only reaches KSvg and KWindowSystem, so the real source compiles
# straight into the test with no View/Corona graph behind it.
ecm_add_test(panelshadowstest.cpp ${CMAKE_SOURCE_DIR}/app/view/panelshadows.cpp
    TEST_NAME panelshadowstest
    LINK_LIBRARIES Qt6::Test Qt6::Core Qt6::Gui KF6::Svg KF6::WindowSystem
)
target_include_directories(panelshadowstest PRIVATE ${CMAKE_SOURCE_DIR}/app/view)
set_tests_properties(panelshadowstest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# The guards that read the checkout instead of linking against it resolve their inputs through
# tests/sourcereader.h, which needs REPO_ROOT. One list beats the bespoke *_PATH macro each of
# them used to invent for the single file it happened to read. Add new source-reading tests here.
foreach(_repo_root_test
    indicatorsknsrctest indicatormetadatatest storageroundtriptest bindingrestoremodetest
    sourceguardtest scriptguardtest sourcereadertest panelbackgroundtest configcontrolstest
    contextmenudefaulttest editmodehandleactiontest)
    target_compile_definitions(${_repo_root_test} PRIVATE REPO_ROOT="${CMAKE_SOURCE_DIR}")
endforeach()

# The indicator packages have to be installable into an arbitrary prefix: DESTDIR staging
# hides an absolute install DESTINATION because the stage path is prepended either way, so
# nothing else in the suite would notice one. The stage sits in /tmp because this build tree
# is in-source and anything written under it would land in the checkout.
add_test(NAME indicatorsinstallprefix
    COMMAND ${CMAKE_COMMAND}
            -DINSTALL_SCRIPT=${CMAKE_BINARY_DIR}/indicators/cmake_install.cmake
            -DSTAGE=/tmp/latte-indicatorsstage-${_latte_stage_id}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/indicators_install_prefix.cmake)
# An inherited DESTDIR would be prepended to the destination and mask an absolute one.
set_tests_properties(indicatorsinstallprefix PROPERTIES ENVIRONMENT "DESTDIR=")

# When coverage is on, instrument every test binary AND the production sources
# linked into it (ecm_add_test compiles the listed app/* sources into the target).
# Add new test names here when adding tests.
if(LATTE_COVERAGE)
    set(_latte_cov_targets
        indicatorsknsrctest templatesnametest storageroundtriptest storageidremappertest
        abstractlayouttest bindingrestoremodetest alternativescreateapplettest sourceguardtest
        scriptguardtest sourcereadertest xdgsandboxtest
        activitiesinfotest activitystatescachetest syncedlaunchersclienttest layershellmappingtest
        windowinfowraptest windowindextest visibilityrevealtest coretypesenumtest appletzoomsizetest
        panelbackgroundtest panelbackgroundscantest cornerregionsscantest configcontrolstest contextmenudefaulttest
        editmodehandleactiontest smartlauncheritemtest tasksbackendtest covselftest
        debugoutputtest
        datatypestest commontoolstest layoutmanagertest settingsmodelstest wmtoolstest
        shortcutstest viewmodelstest screenpooltest plasmascreenpoolnoscreenstest coretoolstest generictoolstest
        menuitemsizehinttest
        addviewdecisiontest viewcontainertransitiontest activitysetalgebratest qmlinvoketest itemhittest
        settingsnameutilstest iconsourceclassifiertest windowtrackingpredicatestest extraviewhintstest viewwindowscantest
        positionergeometrytest enabledbordersdecisiontest storagevalidatortest backgroundimageinfotest
        windowgeometrypredicatestest indicatorfactorytest indicatoruimanagertest panelshadowstest
        screengeometrycalculatortest coronahelperstest startuplayoutplannertest startupplatformtest commandlinetest
        validviewsmapbuildertest viewsyncplantest viewedgestest
        # Tests that link lattedock-objs (the instrumented app objects) belong in this list
        # too: listing them gives their binaries the profile link flag and the export object
        # set, which is what makes the Corona-coupled core count toward whole-app coverage.
        universalsettingstest storagetest genericlayouttest centrallayouttest schemesmodeltest colorsmodeltest viewsmodeltest
        layoutsmodeltest lastactivewindowtest importerlogictest coronaenginegeometrytest
        layoutsmanagertest templatesmanagertest templatenamelocaletest layoutssynchronizertest
        plasmascreenidtest qmlobjectloadertest storageimporttest coronascreenidboundarytest
        viewcontainmentscreentest genericlayoutaddviewtest)
    foreach(_t ${_latte_cov_targets})
        target_compile_options(${_t} PRIVATE ${LATTE_COV_COMPILE_FLAGS})
        target_link_options(${_t} PRIVATE ${LATTE_COV_LINK_FLAGS})
    endforeach()
    # Single source of truth for the coverage object set (read by tests/lib/cxx_cov.sh),
    # so it can't drift from the actually-instrumented targets.
    string(REPLACE ";" "\n" _latte_cov_targets_lines "${_latte_cov_targets}")
    file(WRITE "${CMAKE_BINARY_DIR}/cov_targets.txt" "${_latte_cov_targets_lines}\n")
endif()

add_subdirectory(manual)
add_subdirectory(sceneprobe)
