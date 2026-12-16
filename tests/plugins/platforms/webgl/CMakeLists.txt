# Integration test for the qwebgl platform plugin: it spawns qmlscene with
# QT_QPA_PLATFORM=webgl and plays the role of the browser client, talking
# GL commands to the plugin over websocket.

add_executable(tst_webgl
    parameters.h
    tst_webgl.cpp
    tst_webgl.h
    )

target_link_libraries(tst_webgl PRIVATE
    ${QTX}::Test
    ${QTX}::Quick
    ${QTX}::Network
    ${QTX}::WebSockets
    )

# Mirrors the qmake testcase define: tst_webgl uses it to locate its build
# directory (QFINDTESTDATA and the QT_PLUGIN_PATH fallback that points the
# qmlscene child at the plugin built by this same build tree).
target_compile_definitions(tst_webgl PRIVATE
    "QT_TESTCASE_BUILDDIR=\"${CMAKE_CURRENT_BINARY_DIR}\""
    )

# CMake puts the test binary in <build>/tests/plugins/platforms/webgl,
# mirroring the qmake build: tst_webgl.cpp then finds the plugin at
# <build>/plugins, four levels up from its build directory.
add_test(NAME tst_webgl COMMAND tst_webgl)