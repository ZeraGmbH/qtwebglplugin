# The qwebgl platform plugin: a QPA integration that renders a Qt Quick
# scene in a browser tab by forwarding GL commands over websocket.
#
# This module contains only the plugin interface -- the
# QPlatformIntegrationPlugin factory in qwebglmain.cpp. All
# implementation (QWebGLIntegration, window/screen/context, HTTP and
# websocket servers) lives in the qwebglcore shared library, which the
# plugin links. Layout mirrors zera-classes: module/ holds only the
# factory, lib/ holds the implementation.

add_library(qwebgl MODULE
    qwebglmain.cpp
    )

target_link_libraries(qwebgl PRIVATE
    qwebglcore
    # QPlatformIntegrationPlugin is declared in a QtGuiPrivate header.
    ${QTX}::Gui
    ${QTX}::GuiPrivate
    )

# The plugin metadata referenced by Q_PLUGIN_METADATA (webgl.json) is read
# by the plugin loader from next to the library.
add_custom_command(TARGET qwebgl POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/webgl.json
        $<TARGET_FILE_DIR:qwebgl>/webgl.json
    )

# Output next to where the tests expect the plugin: WEBGL_PLUGINS_DIR (set in
# the top-level CMakeLists.txt) is handed to the tests as a compile define,
# so plugin and tests share one source of truth.
set_target_properties(qwebgl PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${WEBGL_PLUGINS_DIR}/platforms
    )

set(QT_PLUGIN_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/plugins"
    CACHE PATH "Directory the qwebgl plugin is installed into")

install(TARGETS qwebgl
    LIBRARY DESTINATION ${QT_PLUGIN_INSTALL_DIR}/platforms
    )

install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/webgl.json
    DESTINATION ${QT_PLUGIN_INSTALL_DIR}/platforms
    )
