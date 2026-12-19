# The QWebGLClientMonitor library: it keeps track of the browser clients
# connected to the qwebgl platform plugin. The plugin and the hosting
# application both link against it, so the application can use the
# monitor's type instead of the string-based SIGNAL() macro and connect
# to its signals with the compiler-checked function pointer syntax.

include(GenerateExportHeader)

add_library(qwebglclientmonitor SHARED
    qwebglclientmonitor.h
    qwebglclientmonitor.cpp
    )

target_link_libraries(qwebglclientmonitor PUBLIC
    ${QTX}::Core
    )

# The generated <target>_export.h is installed next to the public header.
generate_export_header(qwebglclientmonitor)

target_include_directories(qwebglclientmonitor PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )

# The plugin and the application must link against the same library
# version, hence the soname versioning.
set_target_properties(qwebglclientmonitor PROPERTIES
    SOVERSION 1
    )

install(TARGETS qwebglclientmonitor
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    )

install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/qwebglclientmonitor.h
    ${CMAKE_CURRENT_BINARY_DIR}/qwebglclientmonitor_export.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )