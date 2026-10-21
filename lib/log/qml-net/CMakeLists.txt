# ----------------------------------------------------------------------------
# log-net-module — the `Log.Net` QML module (`import Log.Net`): registers
# QoreLog::Net's NetworkBackend as a QML element. No logic of its own.
# ----------------------------------------------------------------------------
file(GLOB LOG_NET_QML_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

qt_add_library(log-net-module SHARED)
qt_add_qml_module(log-net-module
    URI Log.Net
    VERSION 1.0
    PLUGIN_TARGET log-net-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Log/Net
    SOURCES ${LOG_NET_QML_SOURCES}
)
target_link_libraries(log-net-module PRIVATE QoreLog::Net Qt6::Core Qt6::Qml)
target_compile_options(log-net-module PRIVATE -Wall -Wextra -Wpedantic)

qorelog_install_qml_plugin(log-net-module "${CMAKE_BINARY_DIR}/qml/Log/Net" "Log/Net")
