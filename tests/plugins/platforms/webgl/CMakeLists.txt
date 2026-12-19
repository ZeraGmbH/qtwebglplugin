# Integration tests for the qwebgl platform plugin. test_webgl spawns qmlscene
# with QT_QPA_PLATFORM=webgl and plays the role of the browser client, talking
# GL commands to the plugin over websocket.

add_subdirectory(testlib)

# The testlib locates the plugin built by this build tree relative to this
# directory's build path when the environment does not provide
# QT_PLUGIN_PATH (mirrors the qmake testcase define).
target_compile_definitions(webgl-testlib PRIVATE
    "QT_TESTCASE_BUILDDIR=\"${CMAKE_CURRENT_BINARY_DIR}\""
    )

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
        # QFINDTESTDATA uses it to resolve the QML scenes next to the test
        # sources; the testlib uses the same define for its QT_PLUGIN_PATH
        # fallback (see above).
        target_compile_definitions(${_testname} PRIVATE
            "QT_TESTCASE_BUILDDIR=\"${CMAKE_CURRENT_BINARY_DIR}\""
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