add_library(qwebglclientmonitor SHARED
    qwebglclientmonitor.h
    qwebglclientmonitor.cpp
    )

target_link_libraries(qwebglclientmonitor PUBLIC
    ${QTX}::Core
    )

generate_export_header(qwebglclientmonitor)

target_include_directories(qwebglclientmonitor PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )

set_target_properties(qwebglclientmonitor PROPERTIES VERSION ${PROJECT_VERSION})
set_target_properties(qwebglclientmonitor PROPERTIES SOVERSION ${PROJECT_VERSION_MAJOR})

install(TARGETS qwebglclientmonitor
    EXPORT QtWebGLPluginExport
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

install(FILES
    ${CMAKE_CURRENT_SOURCE_DIR}/qwebglclientmonitor.h
    ${CMAKE_CURRENT_BINARY_DIR}/qwebglclientmonitor_export.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
