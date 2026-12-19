# Shared helper code for the webgl integration tests, following the
# testlib convention of zenux-core (see its zera-timers/testlib). The tests
# themselves are set up in the parent CMakeLists via SETUP_QTESTS.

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