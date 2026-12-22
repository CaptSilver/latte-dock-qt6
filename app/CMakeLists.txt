set(lattedock-app_SRCS
    alternativeshelper.cpp
    apptypes.cpp
    infoview.cpp
    coronahelpers.cpp
    coronaengine.cpp
    lattecorona.cpp
    qmlobjectloader.cpp
    realscreeninfo.cpp
    screengeometrycalculator.cpp
    startuplayoutplanner.cpp
    startupplatform.cpp
    screenpool.cpp
    primaryoutputwatcher.cpp
    commandline.cpp
    debugoutput.cpp
    coretypes.h
)

add_subdirectory(data)
add_subdirectory(declarativeimports)
add_subdirectory(indicator)
add_subdirectory(layout)
add_subdirectory(layouts)
add_subdirectory(package)
add_subdirectory(plasma/extended)
add_subdirectory(settings)
add_subdirectory(settings/generic)
add_subdirectory(settings/actionsdialog)
add_subdirectory(settings/detailsdialog)
add_subdirectory(settings/detailsdialog/delegates)
add_subdirectory(settings/exporttemplatedialog)
add_subdirectory(settings/exporttemplatedialog/delegates)
add_subdirectory(settings/screensdialog)
add_subdirectory(settings/screensdialog/delegates)
add_subdirectory(settings/settingsdialog)
add_subdirectory(settings/settingsdialog/delegates)
add_subdirectory(settings/viewsdialog)
add_subdirectory(settings/viewsdialog/delegates)
add_subdirectory(shortcuts)
add_subdirectory(templates)
add_subdirectory(tools)
add_subdirectory(view)
add_subdirectory(view/helpers)
add_subdirectory(view/indicator)
add_subdirectory(view/settings)
add_subdirectory(view/windowstracker)
add_subdirectory(wm)
add_subdirectory(wm/tracker)

set(latte_dbusXML dbus/org.kde.LatteDock.xml)
qt_add_dbus_adaptor(lattedock-app_SRCS ${latte_dbusXML} lattecorona.h Latte::Corona lattedockadaptor)

ki18n_wrap_ui(lattedock-app_SRCS settings/actionsdialog/actionsdialog.ui)
ki18n_wrap_ui(lattedock-app_SRCS settings/detailsdialog/detailsdialog.ui)
ki18n_wrap_ui(lattedock-app_SRCS settings/exporttemplatedialog/exporttemplatedialog.ui)
ki18n_wrap_ui(lattedock-app_SRCS settings/screensdialog/screensdialog.ui)
ki18n_wrap_ui(lattedock-app_SRCS settings/settingsdialog/settingsdialog.ui)
ki18n_wrap_ui(lattedock-app_SRCS settings/viewsdialog/viewsdialog.ui)

ecm_add_qtwayland_client_protocol(lattedock-app_SRCS
    PROTOCOL ${PLASMA_WAYLAND_PROTOCOLS_DIR}/kde-primary-output-v1.xml
    BASENAME kde-primary-output-v1
)

# Everything except main.cpp builds once into an object library, so the tests can
# link the app's objects as a real target dependency instead of globbing the build
# directory for *.o at configure time -- which matched nothing in a build tree where
# the app had not been compiled yet.
add_library(lattedock-objs OBJECT ${lattedock-app_SRCS})
add_executable(latte-dock main.cpp)

include(FakeTarget.cmake)

# PUBLIC so the tests that link lattedock-objs inherit these rather than each
# repeating the whole list.
target_link_libraries(lattedock-objs PUBLIC
    Qt6::DBus
    Qt6::Quick
    Qt6::Qml
    Plasma::Activities
    KF6::Archive
    KF6::CoreAddons
    KF6::Crash
    KF6::DBusAddons
    KF6::ConfigQml  # KF5::Declarative split in KF6; ConfigPropertyMap moved here, QmlObjectSharedEngine went away
    KF6::GuiAddons
    KF6::GlobalAccel
    KF6::I18n
    KF6::I18nQml
    KF6::IconThemes
    KF6::IconWidgets
    KF6::KIOWidgets
    KF6::Notifications
    KF6::WidgetsAddons
    KF6::NewStuffWidgets  # KF5::NewStuff split into KF6::NewStuffCore + KF6::NewStuffWidgets in KF6
    # KF5::QuickAddons has no KF6 C++ target (kquickcontrolsaddons is QML-only in KF6);
    # the C++ that used it now goes through KCMUtils / PlasmaQuick instead.
    Plasma::Plasma
    KF6::Svg
    KF6::Package
    Plasma::PlasmaQuick
    Plasma::KWaylandClient
    LayerShellQt::Interface
    KF6::XmlGui
    KF6::WindowSystem
    Wayland::Client
)

target_include_directories(lattedock-objs PUBLIC
    ${CMAKE_SOURCE_DIR}/app ${CMAKE_BINARY_DIR}/app)

target_link_libraries(latte-dock PRIVATE lattedock-objs)

# Instrument the app itself under coverage builds so its line coverage is measured:
# the behavioral tests link these objects and the live-dock capture runs this binary.
if(LATTE_COVERAGE)
    target_compile_options(lattedock-objs PRIVATE ${LATTE_COV_COMPILE_FLAGS})
    # INTERFACE: the flags belong on whatever links these objects, not on the
    # object compile step, which does no linking.
    target_link_options(lattedock-objs INTERFACE ${LATTE_COV_LINK_FLAGS})
    target_compile_options(latte-dock PRIVATE ${LATTE_COV_COMPILE_FLAGS})
    target_link_options(latte-dock PRIVATE ${LATTE_COV_LINK_FLAGS})
endif()

configure_file(org.kde.latte-dock.desktop.cmake org.kde.latte-dock.desktop)
configure_file(org.kde.latte-dock.appdata.xml.cmake org.kde.latte-dock.appdata.xml)

install(TARGETS latte-dock ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.kde.latte-dock.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.kde.latte-dock.appdata.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
install(FILES dbus/org.kde.LatteDock.xml DESTINATION ${KDE_INSTALL_DBUSINTERFACEDIR})
install(FILES lattedock.notifyrc DESTINATION ${KDE_INSTALL_KNOTIFYRCDIR})
install(FILES latte-layouts.knsrc DESTINATION  ${KDE_INSTALL_KNSRCDIR})
install(FILES latte-indicators.knsrc DESTINATION  ${KDE_INSTALL_KNSRCDIR})


add_subdirectory(packageplugins)
