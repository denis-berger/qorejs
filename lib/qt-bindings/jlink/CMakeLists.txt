# Qore.JLink: SEGGER RTT. A plugin like all in this folder, see ../CLAUDE.md.
#
# SEGGER's library is opened at run time (jlink-api.cpp), never looked for here: it is proprietary
# and sits in a folder with its version, which would end up in this `.so`. So the plugin builds
# everywhere. Qt6::Network is for the transport over openocd.
file(GLOB QORE_JLINK_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

qt_add_library(qore-jlink-module SHARED)
qt_add_qml_module(qore-jlink-module
    URI Qore.JLink
    VERSION 1.0
    PLUGIN_TARGET qore-jlink-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Qore/JLink
    SOURCES ${QORE_JLINK_SOURCES}
)
target_link_libraries(qore-jlink-module PRIVATE
    qore-core Qt6::Core Qt6::Qml Qt6::Network)
target_compile_options(qore-jlink-module PRIVATE -Wall -Wextra -Wpedantic)

qore_install_qml_module(qore-jlink-module Qore/JLink)
