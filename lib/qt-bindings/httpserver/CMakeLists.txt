# Qore.HttpServer: HTTP and WebSocket server, WebSocket client. A plugin like all in this folder,
# see ../CLAUDE.md.
file(GLOB QORE_HTTPSERVER_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

qt_add_library(qore-httpserver-module SHARED)
qt_add_qml_module(qore-httpserver-module
    URI Qore.HttpServer
    VERSION 1.0
    PLUGIN_TARGET qore-httpserver-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Qore/HttpServer
    SOURCES ${QORE_HTTPSERVER_SOURCES}
)
target_link_libraries(qore-httpserver-module PRIVATE
    qore-core Qt6::Core Qt6::Qml Qt6::Network Qt6::HttpServer Qt6::WebSockets)
target_compile_options(qore-httpserver-module PRIVATE -Wall -Wextra -Wpedantic)

qore_install_qml_module(qore-httpserver-module Qore/HttpServer)
