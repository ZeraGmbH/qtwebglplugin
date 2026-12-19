# The qwebgl platform plugin: a QPA integration that renders a Qt Quick
# scene in a browser tab by forwarding GL commands over websocket.

set(PLUGIN_HEADERS
    qwebglcontext.h
    qwebglfunctioncall.h
    qwebglhttpserver.h
    qwebglintegration.h
    qwebglintegration_p.h
    qwebglplatformservices.h
    qwebglscreen.h
    qwebglwebsocketserver.h
    qwebglwindow.h
    qwebglwindow_p.h
    )

set(PLUGIN_SOURCES
    qwebglcontext.cpp
    qwebglfunctioncall.cpp
    qwebglhttpserver.cpp
    qwebglintegration.cpp
    qwebglmain.cpp
    qwebglplatformservices.cpp
    qwebglscreen.cpp
    qwebglwebsocketserver.cpp
    qwebglwindow.cpp
    webgl.qrc
    )

add_library(qwebgl MODULE
    ${PLUGIN_HEADERS}
    ${PLUGIN_SOURCES}
    )

target_link_libraries(qwebgl PRIVATE
    # The monitor type the plugin creates and hands out through its native
    # interface; the hosting application links the same library.
    qwebglclientmonitor
    ${QTX}::Core
    ${QTX}::CorePrivate
    ${QTX}::Gui
    ${QTX}::GuiPrivate
    ${QTX}::Network
    ${QTX}::WebSockets
    ${QTX}::Quick
    ${QTX}::EventDispatcherSupport
    ${QTX}::EventDispatcherSupportPrivate
    ${QTX}::FontDatabaseSupport
    ${QTX}::FontDatabaseSupportPrivate
    ${QTX}::ThemeSupport
    ${QTX}::ThemeSupportPrivate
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
