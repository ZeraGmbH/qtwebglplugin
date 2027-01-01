# Integration tests: test_webgl spawns qmlscene (webgl) as browser client.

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
        # WEBGL_PLUGINS_DIR: used directly by test_clientmonitor, by
        # webgl-testlib for the qmlscene child process.
        target_compile_definitions(${_testname} PRIVATE
            WEBGL_PLUGINS_DIR="${WEBGL_PLUGINS_DIR}"
            )
    endforeach()
endfunction()

SETUP_QTESTS(
    test_webgl
    test_clientmonitor
    )

# As the hosting application does, test_clientmonitor links the monitor lib.
target_link_libraries(test_clientmonitor
    PRIVATE
    qwebglclientmonitor
    )

# In-process webgl-platform test of QWebGLIntegrationPrivate::handleTouch
# (drives handleTouch() directly, observes delivered QTouchEvents). Links
# qwebglcore for qwebglintegration_p.h / qwebglwindow.h and the Qt private
# headers those pull in, mirroring qwebglcore's own private dependencies.
add_executable(test_touch test_touch.h test_touch.cpp)
add_test(NAME test_touch COMMAND test_touch)
target_link_libraries(test_touch
    PRIVATE
    qwebglcore
    webgl-testlib
    ${QTX}::Core
    ${QTX}::Gui
    ${QTX}::Test
    ${QTX}::CorePrivate
    ${QTX}::GuiPrivate
    ${QTX}::Quick
    ${QTX}::EventDispatcherSupport
    ${QTX}::EventDispatcherSupportPrivate
    ${QTX}::FontDatabaseSupport
    ${QTX}::FontDatabaseSupportPrivate
    ${QTX}::ThemeSupport
    ${QTX}::ThemeSupportPrivate
    )
target_compile_definitions(test_touch PRIVATE
    WEBGL_PLUGINS_DIR="${WEBGL_PLUGINS_DIR}"
    )

# Standalone QWebGLHttpServer test (no websocket server), linked against
# qwebglcore (a MODULE target cannot be linked).
add_executable(test_httpserver test_httpserver.cpp)
add_test(NAME test_httpserver COMMAND test_httpserver)
target_link_libraries(test_httpserver
    PRIVATE
    qwebglcore
    ${QTX}::Core
    ${QTX}::Test
    )
