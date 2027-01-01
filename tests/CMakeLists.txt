# Integration tests for the qwebgl platform plugin. test_webgl spawns qmlscene
# with QT_QPA_PLATFORM=webgl and plays the role of the browser client, talking
# GL commands to the plugin over websocket.

function(SETUP_QTESTS)
    foreach(_testname ${ARGN})
        add_test(NAME ${_testname} COMMAND ${_testname})
        add_executable(${_testname} ${_testname}.h ${_testname}.cpp)
        target_include_directories(${_testname}
            PRIVATE
            $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
            )
        target_link_libraries(${_testname}
            PRIVATE
            ${QTX}::Test
            ${QTX}::Quick
            ${QTX}::Network
            ${QTX}::WebSockets
            # test_clientmonitor calls QPlatformNativeInterface directly.
            ${QTX}::GuiPrivate
            webgl-testlib
            )
        # Tells the test where the qwebgl plugin is built (WEBGL_PLUGINS_DIR,
        # see the top-level CMakeLists.txt). test_clientmonitor uses it
        # directly to set QT_PLUGIN_PATH before the application starts;
        # webgl-testlib (linked above) receives the same define from its own
        # CMakeLists. The QML scenes are found by QFINDTESTDATA via the test
        # sources, so they need no further setup.
        target_compile_definitions(${_testname} PRIVATE
            WEBGL_PLUGINS_DIR="${WEBGL_PLUGINS_DIR}"
            )
    endforeach()
endfunction()

SETUP_QTESTS(
    test_webgl
    test_clientmonitor
    )

# test_clientmonitor uses the QWebGLClientMonitor type from the shared
# library, the way the hosting application does.
target_link_libraries(test_clientmonitor
    PRIVATE
    qwebglclientmonitor
    )

# Unit test for QWebGLHttpServer, linked directly against the plugin
# target instead of running through the webgl platform. It instantiates
# the server standalone (with no websocket server) and exercises the
# custom-request-device polling over a real loopback socket.
add_executable(test_httpserver test_httpserver.cpp)
add_test(NAME test_httpserver COMMAND test_httpserver)
target_include_directories(test_httpserver
    PRIVATE
    ${CMAKE_CURRENT_BINARY_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../plugin
    )
# qwebgl is a MODULE (platform plugin), which CMake refuses to link as a
# target, so link the built file directly instead. The server's
# custom-device path uses no websocket-server symbol at runtime (the
# pointer is null in this test), so only the Qt libraries its code
# references directly are needed here.
add_dependencies(test_httpserver qwebgl)
target_link_libraries(test_httpserver
    PRIVATE
    ${QTX}::Core
    ${QTX}::Gui
    ${QTX}::Network
    ${QTX}::Test
    $<TARGET_FILE:qwebgl>
    )
