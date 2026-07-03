# ----------------------------------------------------------------------------
# Qore.Serial — host-portable QSerialPort binding plugin (roadmap #15, the
# first binding authored in the modular `Qore.*` shape). One `.so`, two doors:
#   - QML door: declarative QML_NAMED_ELEMENT types (SerialPort, SerialPortInfo)
#     the QML engine dlopens on `import Qore.Serial` — works in any host (qoreml,
#     qml), like Tui.
#   - JS door: `qorejs_register_module` entrypoint the qorejs require loader
#     resolves for `require('qore:serial')`.
# Links libqore-core.so (the shared plugin contract: EventTracker + the shared
# helpers that were qt-bindings-base; only the tracker pointer crosses the
# boundary) + Qt6::SerialPort. The qorejs binary does NOT link this — it
# dlopens it via the QML import path.
# ----------------------------------------------------------------------------
file(GLOB QORE_SERIAL_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

qt_add_library(qore-serial-module SHARED)
qt_add_qml_module(qore-serial-module
    URI Qore.Serial
    VERSION 1.0
    PLUGIN_TARGET qore-serial-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Qore/Serial
    SOURCES ${QORE_SERIAL_SOURCES}
)
target_link_libraries(qore-serial-module PRIVATE
    qore-core Qt6::Core Qt6::Qml Qt6::SerialPort)
target_compile_options(qore-serial-module PRIVATE -Wall -Wextra -Wpedantic)

install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/Qore/Serial/"
        DESTINATION "${QML_INSTALL_DIR}/Qore/Serial"
        PATTERN "*.qrc" EXCLUDE)
