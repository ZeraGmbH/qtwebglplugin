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
            qwebglcore
            qwebglclientmonitor
            webgl-testlib
            ${QTX}::Core
            ${QTX}::Gui
            ${QTX}::Test
            ${QTX}::Quick
            ${QTX}::Network
            ${QTX}::WebSockets
            # Private/support headers pulled in by qwebglcore's private
            # headers (test_touch) and QPlatformNativeInterface
            # (test_clientmonitor); mirroring qwebglcore's private deps.
            ${QTX}::CorePrivate
            ${QTX}::GuiPrivate
            ${QTX}::EventDispatcherSupport
            ${QTX}::EventDispatcherSupportPrivate
            ${QTX}::FontDatabaseSupport
            ${QTX}::FontDatabaseSupportPrivate
            ${QTX}::ThemeSupport
            ${QTX}::ThemeSupportPrivate
            )
        # WEBGL_PLUGINS_DIR: used directly by test_clientmonitor and
        # test_touch, by webgl-testlib for the qmlscene child process.
        target_compile_definitions(${_testname} PRIVATE
            WEBGL_PLUGINS_DIR="${WEBGL_PLUGINS_DIR}"
            )
    endforeach()
endfunction()

SETUP_QTESTS(
    test_webgl
    test_clientmonitor
    test_touch
    test_wheel
    test_httpserver
    )
