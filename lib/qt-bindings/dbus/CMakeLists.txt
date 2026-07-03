# ----------------------------------------------------------------------------
# Qore.DBus — host-portable D-Bus bindings plugin. One `.so`, two doors:
#   - QML door: declarative QML_NAMED_ELEMENT type (DBusInterface) the QML
#     engine dlopens on `import Qore.DBus`.
#   - JS door: `qorejs_register_module` entrypoint the qorejs require loader
#     resolves for `require('qore:dbus')`.
# Links libqore-core.so (the shared plugin contract: EventTracker + the helpers
# that were qt-bindings-base) + Qt6::DBus. The qorejs binary does NOT link this
# — it dlopens it via the QML import path.
# ----------------------------------------------------------------------------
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

install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/Qore/DBus/"
        DESTINATION "${QML_INSTALL_DIR}/Qore/DBus"
        PATTERN "*.qrc" EXCLUDE)
