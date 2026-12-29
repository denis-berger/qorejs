# Tui: the terminal widgets, a QML module of its own for any QML host. It needs nothing of qorejs
# and is not linked into it, but loaded: with SHARED and the backing target as PLUGIN_TARGET it is
# one file. STATIC and linked in under EMSCRIPTEN, as lib/wui is (see there).
file(GLOB_RECURSE TUI_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

if(EMSCRIPTEN)
    qt_add_library(tui-module STATIC)
else()
    qt_add_library(tui-module SHARED)
endif()
qt_add_qml_module(tui-module
    URI Tui
    VERSION 1.0
    PLUGIN_TARGET tui-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Tui
    SOURCES ${TUI_SOURCES}
)

# `lib` is for "tui/...". The others are for the generated qmltyperegistrations.cpp, which includes
# headers by their bare names.
target_include_directories(tui-module PRIVATE
    ${CMAKE_SOURCE_DIR}/lib
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/input
    ${CMAKE_CURRENT_SOURCE_DIR}/render
    ${CMAKE_CURRENT_SOURCE_DIR}/terminal
    ${CMAKE_CURRENT_SOURCE_DIR}/vt
    ${CMAKE_CURRENT_SOURCE_DIR}/widgets
    ${YOGA_INCLUDE_DIR})
target_link_libraries(tui-module PRIVATE Qt6::Core Qt6::Qml keyed-list ${YOGA_LIBRARY})
target_compile_options(tui-module PRIVATE -Wall -Wextra -Wpedantic)

if(EMSCRIPTEN)
    target_compile_definitions(tui-module PRIVATE QT_STATICPLUGIN)
else()
    qore_install_qml_module(tui-module Tui)
endif()
