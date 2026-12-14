# Only reached when libplasma has no on-disk QML module for the plasmoid or configuration
# URIs (see tests/CMakeLists.txt). The runner is the one place Qt6QuickTest is needed, so it
# is asked for here and not for every test build.
find_package(Qt6 ${QT_MIN_VERSION} CONFIG QUIET COMPONENTS QuickTest)
if(NOT Qt6QuickTest_FOUND)
    message(FATAL_ERROR
        "Qt6QuickTest is missing. This libplasma ships no QML module for org.kde.plasma.plasmoid "
        "or org.kde.plasma.configuration, so the QML tests need a qmltestrunner that registers "
        "libplasma's plasmoid types first, and building that runner needs the Qt6 QuickTest "
        "development package (qt6-quicktest-devel, qt6-declarative-dev or similar). Install it, "
        "or configure with -DBUILD_TESTING=OFF.")
endif()

add_executable(latteqmltestrunner main.cpp)
target_compile_definitions(latteqmltestrunner PRIVATE
    HAVE_PLASMOID_QML_MODULE=$<BOOL:${HAVE_PLASMOID_QML_MODULE}>
    HAVE_PLASMA_CONFIGURATION_QML_MODULE=$<BOOL:${HAVE_PLASMA_CONFIGURATION_QML_MODULE}>)
target_link_libraries(latteqmltestrunner PRIVATE
    Qt6::Qml Qt6::Quick Qt6::QuickTest KF6::CoreAddons Plasma::Plasma Plasma::PlasmaQuick)
