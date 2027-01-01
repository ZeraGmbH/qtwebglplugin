# qwebgl plugin: QPlatformIntegrationPlugin factory only; implementation
# lives in qwebglcore.

add_library(qwebgl MODULE
    qwebglmain.cpp
    )

target_link_libraries(qwebgl PRIVATE
    qwebglcore
    # QPlatformIntegrationPlugin is declared in a QtGuiPrivate header.
    ${QTX}::Gui
    ${QTX}::GuiPrivate
    )

# webgl.json (Q_PLUGIN_METADATA) must sit next to the library.
add_custom_command(TARGET qwebgl POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/webgl.json
        $<TARGET_FILE_DIR:qwebgl>/webgl.json
    )

# WEBGL_PLUGINS_DIR is also handed to the tests as a compile define.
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
