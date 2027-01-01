# Platform implementation (integration, window/screen/context, HTTP and
# websocket servers). Shared, not a MODULE, so tests can link it directly.
# QWebGLClientMonitor is separate: public API, QtCore only; this library
# uses Qt private headers and installs no headers.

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
    # Served by QWebGLHttpServer (:/webgl/...).
    webgl.qrc
    )

add_library(qwebglcore SHARED
    ${QWEBGLCORE_HEADERS}
    ${QWEBGLCORE_SOURCES}
    )

target_include_directories(qwebglcore PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    )

# PUBLIC: types in the public headers. PRIVATE: *_p.h / Qt private headers.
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
