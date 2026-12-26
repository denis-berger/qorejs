# ----------------------------------------------------------------------------
# qore-qml — host-portable `Qore` QML module (stateless system-scripting
# singletons: Sys, Crypto, Bytes). Self-contained, pure QtCore+Qml — ZERO
# qore-core dependency — so ANY QML host (`qml`, `qmlscene`, qoreml, qorejs)
# can `import Qore` and reach `Sys.*` / `Crypto.*` / `Bytes.*`, exactly like
# the Tui plugin. NOT linked into the qorejs binary; qorejs aliases these
# singletons to bare JS globals via qmlTypeId + singletonInstance.
#
# The async-lifecycle Qore types (Process, TcpSocket, ...) are registered
# imperatively by the qorejs host (lib/qt-bindings/register-qml-bindings.cpp)
# because they retain qore-core's EventTracker; migrating them here is deferred
# (see plans/done/012-js-additional-bindings.md).
# ----------------------------------------------------------------------------
file(GLOB QORE_QML_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

# STATIC under EMSCRIPTEN, linked into the qorejs executable (no dlopen in a
# browser tab) — same recipe as lib/wui/CMakeLists.txt, incl. QT_STATICPLUGIN.
if(EMSCRIPTEN)
    qt_add_library(qore-qml-module STATIC)
else()
    qt_add_library(qore-qml-module SHARED)
endif()
qt_add_qml_module(qore-qml-module
    URI Qore
    VERSION 1.0
    PLUGIN_TARGET qore-qml-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Qore
    SOURCES ${QORE_QML_SOURCES}
)
target_link_libraries(qore-qml-module PRIVATE Qt6::Core Qt6::Qml)
# js-bytes.h, header-only; the library itself stays out.
target_include_directories(qore-qml-module PRIVATE ${CMAKE_SOURCE_DIR}/lib/qore-core)
target_compile_options(qore-qml-module PRIVATE -Wall -Wextra -Wpedantic)
if(EMSCRIPTEN)
    target_compile_definitions(qore-qml-module PRIVATE QT_STATICPLUGIN)
endif()

# Install the loadable plugin + qmldir + .qmltypes into the QML import path so
# external hosts (qml/qmlscene/qoreml) can dlopen it.
if(NOT EMSCRIPTEN)
    qore_install_qml_module(qore-qml-module Qore FLAT)
endif()
