cmake_minimum_required(VERSION 3.16)

project(qtwebglplugin LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

include(FeatureSummary)
include(GNUInstallDirs)

set(QT_MAJOR_VER "5" CACHE STRING "Qt major version")
set(QTX "Qt${QT_MAJOR_VER}")

# The support modules provide the platform-specific event dispatcher, font
# database and theme implementations the plugin relies on (QGenericUnix*).
find_package(${QTX} COMPONENTS
    Core
    Gui
    Network
    WebSockets
    Quick
    Test
    EventDispatcherSupport
    FontDatabaseSupport
    ThemeSupport
    CONFIG REQUIRED)

# Qt5TestConfigExtras.cmake adds QT_TESTCASE_BUILDDIR="${CMAKE_BINARY_DIR}"
# to the Qt5::Test target, i.e. the top-level build directory. The webgl
# test needs the define to point at its own build directory instead (it
# resolves the plugin location relative to it), so drop the automatic
# define here and set a correct one on the test target.
get_target_property(_qt5_test_definitions Qt5::Test INTERFACE_COMPILE_DEFINITIONS)
if (_qt5_test_definitions)
    list(REMOVE_ITEM _qt5_test_definitions
        "QT_TESTCASE_BUILDDIR=\"${CMAKE_BINARY_DIR}\"")
    set_target_properties(Qt5::Test PROPERTIES
        INTERFACE_COMPILE_DEFINITIONS "${_qt5_test_definitions}")
endif()

# Same defines as the qmake build (qtwebglplugin.pro): the code must not
# rely on Qt's Java-style iterators or foreach.
add_compile_definitions(QT_NO_JAVA_STYLE_ITERATORS QT_NO_FOREACH)

enable_testing()

add_subdirectory(src/plugins/platforms/webgl)
add_subdirectory(tests/plugins/platforms/webgl)

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)