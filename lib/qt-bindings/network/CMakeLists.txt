# Qore.Network: TCP, UDP, TLS and HTTP client. A plugin like all in this folder, see ../CLAUDE.md.
file(GLOB QORE_NETWORK_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

qt_add_library(qore-network-module SHARED)
qt_add_qml_module(qore-network-module
    URI Qore.Network
    VERSION 1.0
    PLUGIN_TARGET qore-network-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Qore/Network
    SOURCES ${QORE_NETWORK_SOURCES}
)
target_link_libraries(qore-network-module PRIVATE
    qore-core Qt6::Core Qt6::Qml Qt6::Network)
target_compile_options(qore-network-module PRIVATE -Wall -Wextra -Wpedantic)

qore_install_qml_module(qore-network-module Qore/Network)
