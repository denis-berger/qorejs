# ----------------------------------------------------------------------------
# Qore.LogNet — the network log SINK for the Log plugin. One `.so`, two doors:
#   - QML door:  import Qore.LogNet → NetworkBackend { host; port; ... } element
#   - JS door:   require('qore:lognet') → { NetworkBackend }
# A NetworkBackend subclasses LogBackend (from liblog-module.so — the Log
# plugin), so this plugin LINKS log-module across the .so boundary (the base's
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
    log-module Qt6::Core Qt6::Qml Qt6::Network)
# log-backend.h / log-filter.h / log-core.h live in lib/log (log-module does not
# export its include dir).
target_include_directories(qore-lognet-module PRIVATE
    ${CMAKE_SOURCE_DIR}/lib/log)
target_compile_options(qore-lognet-module PRIVATE -Wall -Wextra -Wpedantic)

# The base class lives in liblog-module.so under qml/Log/. At install the plugin
# sits at <qml>/Qore/LogNet/; the Log plugin at <qml>/Log/ — two levels up then
# into Log. $ORIGIN-relative RPATH resolves the DT_NEEDED liblog-module.so
# without LD_LIBRARY_PATH. (The build tree resolves it via CMake's default
# build RPATH pointing at build/qml/Log.)
set_target_properties(qore-lognet-module PROPERTIES
    INSTALL_RPATH "$ORIGIN/../../Log")

install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/Qore/LogNet/"
        DESTINATION "${QML_INSTALL_DIR}/Qore/LogNet"
        PATTERN "*.qrc" EXCLUDE)
