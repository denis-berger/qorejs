# ----------------------------------------------------------------------------
# Qore.LogNet — the network log SINK for the Log plugin. One `.so`, two doors:
#   - QML door:  import Qore.LogNet → NetworkBackend { host; port; ... } element
#   - JS door:   require('qore:lognet') → { NetworkBackend }
# A NetworkBackend subclasses LogBackend (from libqorelog.so — the logging
# core), so this plugin LINKS QoreLog::Core across the .so boundary (the base's
# vtable/staticMetaObject are exported), plus Qt6::Network for the socket. It
# does NOT link qore-core: a log sink is passive (no EventTracker lifecycle) and
# host-portable, so it also loads under bare qoreml. The qorejs binary never
# links it — the require loader / QML engine dlopen it via the import path.
#
# Kept OUT of lib/log so that pure-Core+Qml plugin never pulls Qt6::Network.
# ----------------------------------------------------------------------------
file(GLOB QORE_LOGNET_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

qt_add_library(qore-lognet-module SHARED)
qt_add_qml_module(qore-lognet-module
    URI Qore.LogNet
    VERSION 1.0
    PLUGIN_TARGET qore-lognet-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Qore/LogNet
    SOURCES ${QORE_LOGNET_SOURCES}
)
target_link_libraries(qore-lognet-module PRIVATE
    QoreLog::Core Qt6::Core Qt6::Qml Qt6::Network)
target_compile_options(qore-lognet-module PRIVATE -Wall -Wextra -Wpedantic)
# libqorelog.so installs to the lib dir; qorelog_install_qml_plugin (lib/log)
# gives the plugin an $ORIGIN RUNPATH to it.
qorelog_install_qml_plugin(qore-lognet-module
    "${CMAKE_BINARY_DIR}/qml/Qore/LogNet" "Qore/LogNet")
