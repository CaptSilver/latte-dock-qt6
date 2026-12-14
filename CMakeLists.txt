project(lattedock)
cmake_minimum_required(VERSION 3.16 FATAL_ERROR)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(VERSION 0.10.77)
set(AUTHOR "Michail Vourlakos, Smith Ar")
set(EMAIL "mvourlakos@gmail.com, audoban@openmailbox.org")
set(WEBSITE "https://userbase.kde.org/LatteDock")
set(BUG_ADDRESS "https://bugs.kde.org/enter_bug.cgi?product=lattedock")
set(FAQS "https://userbase.kde.org/LatteDock/FAQ")

set(QT_MIN_VERSION "6.7.0")
set(KF6_MIN_VERSION "6.8.0") # KLocalizedQmlContext
# Plasma versions on its own series, not Frameworks': a distro can ship Plasma
# 6.4.2 next to KF6 6.16. Requiring the Frameworks floor from a Plasma package
# rejects that pairing for a version number that never meant anything about it.
# The floor is the oldest libplasma the tree is built and tested against: 6.4.2, which is
# what openSUSE Leap 16.0 ships (Mageia 10 ships 6.5.5). Before 6.7.90 libplasma has int
# screen ids, no Containment::setScreen and SharedQmlEngine instead of
# PlasmaQuick::globalEngine(); app/libplasmaapi.h picks the API and its
# LATTE_LIBPLASMA_6_8_API users bridge the difference.
set(PLASMA_MIN_VERSION "6.4.2")
set(KDE_COMPILERSETTINGS_LEVEL "6.5.0")

set(KF6_LOCALE_PREFIX "")

find_package(ECM ${KF6_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(CheckIncludeFiles)
include(CMakePackageConfigHelpers)
include(ECMOptionalAddSubdirectory)
include(ECMQtDeclareLoggingCategory)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(KDEPackageAppTemplates)
include(WriteBasicConfigVersionFile)


find_package(Qt6 ${QT_MIN_VERSION} CONFIG REQUIRED COMPONENTS DBus Gui Qml Quick Widgets WaylandClient Test)

# KF6 frameworks (Fedora 44 has no umbrella KF6 config -> find each individually)
find_package(KF6Archive ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6CoreAddons ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6GuiAddons ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6Crash ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6DBusAddons ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6GlobalAccel ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6I18n ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6IconThemes ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6KIO ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6NewStuff ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6Notifications ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6WindowSystem ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6XmlGui ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6Package ${KF6_MIN_VERSION} REQUIRED)
find_package(KF6Config ${KF6_MIN_VERSION} REQUIRED)
# Transitively required by Plasma::Plasma's link interface (configure fails without it).
find_package(KF6KirigamiPlatform ${KF6_MIN_VERSION} REQUIRED)

# De-umbrella'd in Plasma 6 -> their own find_package calls
find_package(Plasma ${PLASMA_MIN_VERSION} REQUIRED)
find_package(PlasmaQuick ${PLASMA_MIN_VERSION} REQUIRED)
find_package(PlasmaActivities ${PLASMA_MIN_VERSION} REQUIRED)
find_package(KF6Service ${KF6_MIN_VERSION} REQUIRED)
# Launcher badge/progress in the tasks plugin reads NotificationManager job data.
find_package(LibNotificationManager REQUIRED)
# Recent-document and jump-list actions in the tasks backend query the activity store.
find_package(PlasmaActivitiesStats ${PLASMA_MIN_VERSION} REQUIRED)
# parentPid() resolves a process tree to match audio streams to tasks.
find_package(KSysGuard ${PLASMA_MIN_VERSION} REQUIRED)
# Plasma::Svg split out as KSvg in Plasma 6; both QML and C++ callers need it.
find_package(KF6Svg ${KF6_MIN_VERSION} REQUIRED)
find_package(KWayland REQUIRED)
# Dock anchoring goes through layer-shell on Wayland.
find_package(LayerShellQt REQUIRED)

# LayerShellQt::Window::setScreen() pins the surface to an output. It does not exist in the
# LayerShellQt that ships with Plasma 6.4/6.5 (openSUSE Leap, Mageia 10), so detect it instead
# of keying off a version. Where it is missing the layer surface goes to whatever
# QWindow::screen() was when the surface was created, so the window's screen has to be right
# before it is first shown.
include(CheckCXXSourceCompiles)
set(CMAKE_REQUIRED_LIBRARIES LayerShellQt::Interface)
check_cxx_source_compiles("
#include <LayerShellQt/Window>
int main() { LayerShellQt::Window *w = nullptr; w->setScreen(nullptr); return 0; }
" HAVE_LAYERSHELLQT_SETSCREEN)
unset(CMAKE_REQUIRED_LIBRARIES)

# Plasma_VERSION (libplasma) stands in for the old LibTaskManager_VERSION; same workspace release.
add_definitions(-DPLASMA_WORKSPACE_VERSION="${Plasma_VERSION}")


find_package(QtWaylandScanner REQUIRED)
find_package(PlasmaWaylandProtocols 1.6 REQUIRED)
find_package(Wayland REQUIRED COMPONENTS Client)

message(STATUS "KF6 VERSION : ${KF6Config_VERSION}")


include(ECMFindQmlModule)
ecm_find_qmlmodule(QtQuick 6.6)
ecm_find_qmlmodule(QtQuick.Layouts 6.6)
# QtQuick.Controls 1.x, QtQuick.Controls.Styles.Plasma, QtGraphicalEffects are Qt5-only;
# org.kde.plasma.* QML module checks return in Phases 6-7 (QQC2 + KSvg/Kirigami port).

configure_file(${CMAKE_CURRENT_SOURCE_DIR}/app/config-latte.h.cmake
               ${CMAKE_CURRENT_BINARY_DIR}/app/config-latte.h)

#hide warnings
string(REPLACE "-Wall" "" CMAKE_CXX_FLAGS ${CMAKE_CXX_FLAGS})
string(REPLACE "-Wdeprecated-declarations" "" CMAKE_CXX_FLAGS ${CMAKE_CXX_FLAGS})
string(REPLACE "-Wreorder" "" CMAKE_CXX_FLAGS ${CMAKE_CXX_FLAGS})
string(REPLACE "-Wunused-variable" "" CMAKE_CXX_FLAGS ${CMAKE_CXX_FLAGS})
string(REPLACE "-Wunused-parameter" "" CMAKE_CXX_FLAGS ${CMAKE_CXX_FLAGS})

#add format security check
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wformat -Werror=format-security")

# A QObject that moc sees first as a forward-declared pointer and later defines is a hard
# static_assert ("Meta Types must be fully defined") from Qt 6.12 on, because AUTOMOC compiles
# every moc file in one translation unit. Older Qt only gets GCC's sfinae-incomplete warning, so
# make that warning fatal to catch it here. The fix is Q_MOC_INCLUDE of the defining header.
include(CheckCXXCompilerFlag)
check_cxx_compiler_flag(-Werror=sfinae-incomplete HAVE_WERROR_SFINAE_INCOMPLETE)
if(HAVE_WERROR_SFINAE_INCOMPLETE)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Werror=sfinae-incomplete")
endif()

message(STATUS "COMPILER FLAGS : ${CMAKE_CXX_FLAGS}")

# Share Same Core Types between declarativeimports and app
set(CORETYPESHEADER "LIBCORETYPES_H")
configure_file(declarativeimports/coretypes.h.in declarativeimports/core/types.h)
set(CORETYPESHEADER "APPCORETYPES_H")
configure_file(declarativeimports/coretypes.h.in app/coretypes.h)
set(CORETYPESHEADER "LATTEGENERALCONTAINMENTTYPES_H")
configure_file(declarativeimports/coretypes.h.in containment/plugin/lattetypes.h)

# Share App::Settings::GenericTools to containment actions
configure_file(app/settings/generic/generictools.h containmentactions/contextmenu/generictools.h)
configure_file(app/settings/generic/generictools.cpp containmentactions/contextmenu/generictools.cpp)
configure_file(app/data/contextmenudata.h containmentactions/contextmenu/contextmenudata.h)

# Clang source-based coverage. OFF by default; production and RPM builds stay on
# gcc. Defined before the subdirectories so the production app target picks up the
# flags too: with LATTE_COVERAGE on, the whole latte-dock app is instrumented and
# the coverage gate measures real whole-app line coverage (test-linked sources +
# the behavioral tests that link the app objects + the live-dock capture).
option(LATTE_COVERAGE "Enable Clang source-based coverage instrumentation" OFF)
if(LATTE_COVERAGE)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR "LATTE_COVERAGE requires Clang (found ${CMAKE_CXX_COMPILER_ID}); configure with -DCMAKE_CXX_COMPILER=clang++")
    endif()
    set(LATTE_COV_COMPILE_FLAGS -fprofile-instr-generate -fcoverage-mapping -g -O0)
    set(LATTE_COV_LINK_FLAGS -fprofile-instr-generate)
    message(STATUS "LATTE_COVERAGE on: instrumenting the app + test targets")
endif()

# subdirectories
add_subdirectory(declarativeimports)
add_subdirectory(indicators)
add_subdirectory(app)
add_subdirectory(containmentactions)
add_subdirectory(containment)
add_subdirectory(icons)
add_subdirectory(plasmoid)
add_subdirectory(shell)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

ki18n_install(po)
