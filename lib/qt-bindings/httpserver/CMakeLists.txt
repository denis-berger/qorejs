# ----------------------------------------------------------------------------
# Qore.HttpServer — host-portable HTTP server binding plugin. One `.so`, two
# doors:
#   - QML door: declarative QML_NAMED_ELEMENT(HttpServer) the QML engine
#     dlopens on `import Qore.HttpServer` — works in any host (qoreml, qml).
#   - JS door: `qorejs_register_module` entrypoint the qorejs require loader
#     resolves for `require('qore:httpserver')`.
# Links libqore-core.so (the shared plugin contract) + Qt6::HttpServer (which
# itself pulls Qt6::Network). The qorejs binary does NOT link this — it dlopens
# it via the QML import path.
# ----------------------------------------------------------------------------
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

install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/Qore/HttpServer/"
        DESTINATION "${QML_INSTALL_DIR}/Qore/HttpServer"
        PATTERN "*.qrc" EXCLUDE)
