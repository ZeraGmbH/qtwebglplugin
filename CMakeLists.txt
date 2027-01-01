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
include(CMakePackageConfigHelpers)
include(GenerateExportHeader)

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

# Where the qwebgl plugin is built; plugin and tests share this path.
set(WEBGL_PLUGINS_DIR "${CMAKE_BINARY_DIR}/plugins")

# The code must not rely on Qt's Java-style iterators or foreach.
add_compile_definitions(QT_NO_JAVA_STYLE_ITERATORS QT_NO_FOREACH)

enable_testing()

add_subdirectory(libs)
add_subdirectory(plugin)
add_subdirectory(tests)
add_subdirectory(testlib)

write_basic_package_version_file(
    QtWebGLPluginConfigVersion.cmake
    VERSION ${PACKAGE_VERSION}
    COMPATIBILITY SameMajorVersion
)
configure_file(QtWebGLPluginConfig.cmake.in QtWebGLPluginConfig.cmake @ONLY)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/QtWebGLPluginConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/QtWebGLPluginConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/QtWebGLPlugin
)

install(EXPORT QtWebGLPluginExport
    FILE QtWebGLPluginTargets.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/QtWebGLPlugin
)

feature_summary(WHAT ALL FATAL_ON_MISSING_REQUIRED_PACKAGES)
