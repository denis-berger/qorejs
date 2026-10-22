# `import Log`: the Log singleton over libqorelog.
file(GLOB LOG_QML_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

# wasm: no dlopen; static plugin linked into the executable.
if(EMSCRIPTEN)
    qt_add_library(log-module STATIC)
else()
    qt_add_library(log-module SHARED)
endif()
qt_add_qml_module(log-module
    URI Log
    VERSION 1.0
    PLUGIN_TARGET log-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Log
    SOURCES ${LOG_QML_SOURCES}
)
target_link_libraries(log-module PUBLIC QoreLog::Core PRIVATE Qt6::Core Qt6::Qml)
target_compile_options(log-module PRIVATE -Wall -Wextra -Wpedantic)
if(EMSCRIPTEN)
    target_compile_definitions(log-module PRIVATE QT_STATICPLUGIN)
endif()

if(NOT EMSCRIPTEN)
    qorelog_install_qml_plugin(log-module "${CMAKE_BINARY_DIR}/qml/Log" "Log")
endif()
