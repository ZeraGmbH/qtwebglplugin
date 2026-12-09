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
    EventDispatcherSupport
    FontDatabaseSupport
    ThemeSupport
    CONFIG REQUIRED)

# Same defines as the qmake build (qtwebglplugin.pro): the code must not
# rely on Qt's Java-style iterators or foreach.
add_compile_definitions(QT_NO_JAVA_STYLE_ITERATORS QT_NO_FOREACH)

add_subdirectory(src/plugins/platforms/webgl)

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)