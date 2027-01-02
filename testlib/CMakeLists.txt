# Shared helper code for the webgl integration tests

add_library(webgl-testlib STATIC
    webgltesthelper.h
    webgltesthelper.cpp
    parameters.h
    recordingwindow.h
    recordingwindow.cpp
    polldevice.h
    polldevice.cpp
    preguiappenvironment.h preguiappenvironment.cpp
    )

target_include_directories(webgl-testlib PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    )

# WEBGL_PLUGINS_DIR: plugin location for the qmlscene child process,
# unless QT_PLUGIN_PATH is already set.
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
