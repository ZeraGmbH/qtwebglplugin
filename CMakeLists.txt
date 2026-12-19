cmake_minimum_required(VERSION 3.16)

project(qtwebglplugin LANGUAGES CXX)
project(qtwebglplugin
    LANGUAGES CXX
    VERSION 5.14.2
)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

include(FeatureSummary)
include(GNUInstallDirs)

set(QT_MAJOR_VER "5" CACHE STRING "Qt major version")
set(QTX "Qt${QT_MAJOR_VER}")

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

# Single source of truth for where the qwebgl platform plugin is built. The
# plugin target outputs into ${WEBGL_PLUGINS_DIR}/platforms (see plugin/),
# and the integration tests are handed the same absolute path as the
# WEBGL_PLUGINS_DIR compile define. Loading the plugin from the build tree
# therefore needs no hardcoded relative ".." paths that would silently break
# whenever the source or build layout changes.
set(WEBGL_PLUGINS_DIR "${CMAKE_BINARY_DIR}/plugins")

# The code must not rely on Qt's Java-style iterators or foreach.
add_compile_definitions(QT_NO_JAVA_STYLE_ITERATORS QT_NO_FOREACH)

enable_testing()

add_subdirectory(libs)
add_subdirectory(plugin)
add_subdirectory(tests)
add_subdirectory(testlib)

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
