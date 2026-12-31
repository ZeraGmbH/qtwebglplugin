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

# test_webgl uses QTEST_MAIN, so a QApplication (and thus a GUI platform
# plugin) is created for the test process itself, even though the tests
# only spawn qmlscene with QT_QPA_PLATFORM=webgl. In headless CI there is
# no X server, so the default xcb platform aborts before the first test.
# Give the test process a dummy platform; test_clientmonitor must NOT get
# this: its main() selects the webgl platform itself before creating the
# application, and needs the real plugin under test.
set_tests_properties(test_webgl
    PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
