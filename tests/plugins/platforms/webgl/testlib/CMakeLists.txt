# Shared helper code for the webgl integration tests

add_library(webgl-testlib STATIC
    webgltesthelper.h
    webgltesthelper.cpp
    parameters.h
    )

target_include_directories(webgl-testlib PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    )

target_link_libraries(webgl-testlib PUBLIC
    ${QTX}::Core
    ${QTX}::Gui
    ${QTX}::Network
    ${QTX}::WebSockets
    ${QTX}::Test
    )