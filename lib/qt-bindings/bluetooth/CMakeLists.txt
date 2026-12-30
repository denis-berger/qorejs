# Qore.Bluetooth: scan and GATT client over Qt6::Bluetooth; advertising, GATT server and pairing agent
# over BlueZ's D-Bus interfaces (Qt6::DBus, which Qt Bluetooth needs on Linux anyway). A plugin like
# all in this folder, see ../CLAUDE.md.
file(GLOB QORE_BLUETOOTH_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

qt_add_library(qore-bluetooth-module SHARED)
qt_add_qml_module(qore-bluetooth-module
    URI Qore.Bluetooth
    VERSION 1.0
    PLUGIN_TARGET qore-bluetooth-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Qore/Bluetooth
    SOURCES ${QORE_BLUETOOTH_SOURCES}
)
target_link_libraries(qore-bluetooth-module PRIVATE
    qore-core Qt6::Core Qt6::Qml Qt6::Bluetooth Qt6::DBus)
target_compile_options(qore-bluetooth-module PRIVATE -Wall -Wextra -Wpedantic)

qore_install_qml_module(qore-bluetooth-module Qore/Bluetooth)
