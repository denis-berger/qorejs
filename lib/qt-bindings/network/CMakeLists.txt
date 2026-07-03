# ----------------------------------------------------------------------------
# Qore.Network — host-portable network bindings plugin. One `.so`, two doors:
#   - QML door: declarative QML_NAMED_ELEMENT types (TcpSocket, TcpServer,
#     UdpSocket, NetworkAccessManager, NetworkRequest) the QML engine dlopens on
#     `import Qore.Network` — works in any host (qoreml, qml), like Tui.
#   - JS door: `qorejs_register_module` entrypoint the qorejs require loader
#     resolves for `require('qore:network')`.
# Links libqore-core.so (the shared plugin contract: EventTracker + the shared
# helpers that were qt-bindings-base; only the tracker pointer crosses the
# boundary) + Qt6::Network. The qorejs binary does NOT link this — it dlopens
# it via the QML import path.
# ----------------------------------------------------------------------------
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

install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/Qore/Network/"
        DESTINATION "${QML_INSTALL_DIR}/Qore/Network"
        PATTERN "*.qrc" EXCLUDE)
