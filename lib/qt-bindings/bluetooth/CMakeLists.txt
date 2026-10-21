# ----------------------------------------------------------------------------
# Qore.Bluetooth — BLE central binding plugin (Qt6::Bluetooth; the Linux
# backend is the same BlueZ D-Bus path bleak uses when BlueZ >= 5.42).
# One `.so`, two doors:
#   - QML door: declarative QML_NAMED_ELEMENT types (BluetoothDeviceDiscoveryAgent,
#     Bluetooth singleton, LEAdvertisement) on `import Qore.Bluetooth`.
#   - JS door: `qorejs_register_module` for `require('qore:bluetooth')` —
#     QBluetoothDeviceDiscoveryAgent + Bluetooth.central() factory + the
#     QLowEnergyController/QLowEnergyService metaobjects (enum mirrors).
# Links libqore-core.so (the shared plugin contract) + Qt6::Bluetooth + Qt6::DBus
# (LEAdvertisement talks to BlueZ directly; Qt Bluetooth's Linux backend
# already depends on QtDBus).
# The qorejs binary does NOT link this — it dlopens it via the QML import path.
# ----------------------------------------------------------------------------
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

install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/Qore/Bluetooth/"
        DESTINATION "${QML_INSTALL_DIR}/Qore/Bluetooth"
        PATTERN "*.qrc" EXCLUDE)
