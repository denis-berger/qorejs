# ----------------------------------------------------------------------------
# Tui — standalone QML module (terminal widget set + Yoga layout).
# Self-contained: zero dependency on qorejs core. Built as a dynamically
# loadable QML plugin so ANY QML host (`qml`, `qmlscene`, qorejs) can
# `import Tui`. NOT linked into the qorejs binary.
# ----------------------------------------------------------------------------
# SHARED + PLUGIN_TARGET == backing target → one self-contained, dynamically
# loadable plugin (libtui-module.so), so external hosts (qml/qmlscene) can
# dlopen it from the import path. STATIC and linked into qorejs under EMSCRIPTEN, as
# lib/wui is (see there).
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

# `lib` (parent of this `tui/` dir) resolves the inter-header "tui/..." includes;
# the per-directory entries let the generated qmltyperegistrations.cpp resolve
# its bare-basename `#include <button.h>` / `<tui-layout.h>` guards (moc records
# only basenames).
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

# Install the loadable plugin + qmldir + .qmltypes into the QML import path.
# The .qrc is a build-time artifact; not needed at runtime.
if(EMSCRIPTEN)
    target_compile_definitions(tui-module PRIVATE QT_STATICPLUGIN)
else()
    qore_install_qml_module(tui-module Tui)
endif()
