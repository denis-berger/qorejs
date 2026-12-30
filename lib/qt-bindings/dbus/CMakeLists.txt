# Qore.DBus: D-Bus calls, signals and exported objects. A plugin like all in this folder, see
# ../CLAUDE.md.
file(GLOB QORE_DBUS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

qt_add_library(qore-dbus-module SHARED)
qt_add_qml_module(qore-dbus-module
    URI Qore.DBus
    VERSION 1.0
    PLUGIN_TARGET qore-dbus-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Qore/DBus
    SOURCES ${QORE_DBUS_SOURCES}
)
target_link_libraries(qore-dbus-module PRIVATE
    qore-core Qt6::Core Qt6::Qml Qt6::DBus)
target_compile_options(qore-dbus-module PRIVATE -Wall -Wextra -Wpedantic)

qore_install_qml_module(qore-dbus-module Qore/DBus)
