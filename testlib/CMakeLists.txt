# Shared helper code for the webgl integration tests

add_library(webgl-testlib STATIC
    webgltesthelper.h
    webgltesthelper.cpp
    parameters.h
    )

target_include_directories(webgl-testlib PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    )

# The testlib tells the qmlscene child process where the qwebgl plugin is
# built (WEBGL_PLUGINS_DIR, see the top-level CMakeLists.txt) so it can load
# it from the build tree when the environment does not already provide
# QT_PLUGIN_PATH.
target_compile_definitions(webgl-testlib PRIVATE
    WEBGL_PLUGINS_DIR="${WEBGL_PLUGINS_DIR}"
    )

target_link_libraries(webgl-testlib PUBLIC
    ${QTX}::Core
    ${QTX}::Gui
    ${QTX}::Network
    ${QTX}::WebSockets
    ${QTX}::Test
    )
