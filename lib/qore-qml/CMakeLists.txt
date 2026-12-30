# `import Qore`: Sys, Crypto, Bytes, Fs and Mime, for any QML host. Links Qt only. qorejs makes JS
# globals of them, and adds Process and FileSystemWatcher to the URI itself, since those need the
# EventTracker (lib/qt-bindings/register-qml-bindings.cpp).
file(GLOB QORE_QML_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

# wasm: no dlopen; static plugin linked into the executable.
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

if(NOT EMSCRIPTEN)
    qore_install_qml_module(qore-qml-module Qore FLAT)
endif()
