# ----------------------------------------------------------------------------
# log-module — the `Log` QML module (`import Log`): the `Log` singleton over
# libqorelog. Holds no dispatch state of its own (that is LogCore, in core/).
# ----------------------------------------------------------------------------
file(GLOB LOG_QML_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

# STATIC under EMSCRIPTEN, linked into the qorejs executable (no dlopen in a
# browser tab) — same recipe as lib/wui/CMakeLists.txt, incl. QT_STATICPLUGIN.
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
# log-logger.h is still a private core header (§4.1 moves Logger here).
target_include_directories(log-module PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../core)
target_compile_options(log-module PRIVATE -Wall -Wextra -Wpedantic)
if(EMSCRIPTEN)
    target_compile_definitions(log-module PRIVATE QT_STATICPLUGIN)
endif()

# Install the loadable plugin + qmldir + .qmltypes into the QML import path so
# external hosts (qml/qmlscene/qoreml) can dlopen it. The plugin goes through
# install(TARGETS) so CMake rewrites its RUNPATH to $ORIGIN → the lib dir
# (libqorelog.so); a plain directory copy would keep the build-tree RUNPATH.
if(NOT EMSCRIPTEN)
    qorelog_install_qml_plugin(log-module "${CMAKE_BINARY_DIR}/qml/Log" "Log")
endif()
