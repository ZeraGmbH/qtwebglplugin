# The webgl platform implementation: QWebGLIntegration and the QPA
# platform classes (window, screen, OpenGL context, platform services)
# plus the HTTP and websocket servers and the GL function-call event.
#
# This is a shared library, not a plugin module, so that tests and other
# code can link it directly -- CMake refuses to link to a MODULE target,
# which previously forced test_httpserver to link the built plugin file
# ($<TARGET_FILE:qwebgl>) and to reach into ../plugin for its headers.
# The plugin itself (plugin/) contains only the
# QPlatformIntegrationPlugin factory (qwebglmain.cpp) and links this
# library. Layout mirrors zera-classes: lib/ holds the implementation,
# module/ holds only the factory.
#
# QWebGLClientMonitor deliberately lives in its own library
# (qwebglclientmonitor): it is the public API the hosting application
# links against, with only QtCore as a dependency. This library, by
# contrast, uses Qt private headers and the platform-private Qt support
# modules, so it is not a public API surface and installs no headers.

set(QWEBGLCORE_HEADERS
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

set(QWEBGLCORE_SOURCES
    qwebglcontext.cpp
    qwebglfunctioncall.cpp
    qwebglhttpserver.cpp
    qwebglintegration.cpp
    qwebglplatformservices.cpp
    qwebglscreen.cpp
    qwebglwebsocketserver.cpp
    qwebglwindow.cpp
    # Served by QWebGLHttpServer (:/webgl/...), which lives here, not in
    # the plugin module. The resources are registered when this library
    # is loaded, whether by the plugin or by a test linking it directly.
    webgl.qrc
    )

add_library(qwebglcore SHARED
    ${QWEBGLCORE_HEADERS}
    ${QWEBGLCORE_SOURCES}
    )

target_include_directories(qwebglcore PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    )

# PUBLIC: needed to compile against the headers above (QPA public
# headers, QtNetwork/QtWebSockets types in the public headers).
# PRIVATE: only used by this library's own .cpp files -- the *_p.h
# headers and the Qt private headers they pull in.
target_link_libraries(qwebglcore PUBLIC
    qwebglclientmonitor
    ${QTX}::Core
    ${QTX}::Gui
    ${QTX}::Network
    ${QTX}::WebSockets
    )
target_link_libraries(qwebglcore PRIVATE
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

set_target_properties(qwebglcore PROPERTIES VERSION ${PROJECT_VERSION})
set_target_properties(qwebglcore PROPERTIES SOVERSION ${PROJECT_VERSION_MAJOR})

install(TARGETS qwebglcore
    EXPORT QtWebGLPluginExport
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    )
