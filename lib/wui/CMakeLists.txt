# Wui: HTML elements as QML types, rendered by a BROWSER over a WebSocket. Like Tui a QML module of
# its own, Core+Qml only: it does not link Qore.HttpServer either, Page talks to a duck-typed channel
# (wui-page.h). The files in elements/ come from wui-schema.json (codegen.js).
file(GLOB WUI_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
# capabilities/: elements written by hand, their browser half is web/capabilities.js. `--serve-web`
# serves web/ at /_qore/mod/Wui/.
file(GLOB WUI_ELEMENTS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/elements/*.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/capabilities/*.qml")
file(GLOB WUI_WEB RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/web/*")
# The files are in subfolders, but have to be top-level types of the module.
foreach(f IN LISTS WUI_ELEMENTS)
    get_filename_component(alias "${f}" NAME)
    set_source_files_properties("${f}" PROPERTIES QT_RESOURCE_ALIAS "${alias}")
endforeach()

# STATIC under EMSCRIPTEN and linked into the qorejs executable: no dlopen in a browser tab. Its
# <plugin>init object library (Q_IMPORT_PLUGIN) comes along with target_link_libraries.
if(EMSCRIPTEN)
    qt_add_library(wui-module STATIC)
else()
    qt_add_library(wui-module SHARED)
endif()
qt_add_qml_module(wui-module
    URI Wui
    VERSION 1.0
    PLUGIN_TARGET wui-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Wui
    SOURCES ${WUI_SOURCES}
    QML_FILES ${WUI_ELEMENTS}
    RESOURCES wui-schema.json ${WUI_WEB}
)
target_include_directories(wui-module PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(wui-module PRIVATE Qt6::Core Qt6::Qml keyed-list)
target_compile_options(wui-module PRIVATE -Wall -Wextra -Wpedantic)
if(EMSCRIPTEN)
    # Qt sets this only in qt6_add_plugin, which qt_add_qml_module skips when PLUGIN_TARGET is the
    # backing target. Without it moc emits the DYNAMIC entry points, and Q_IMPORT_PLUGIN cannot link.
    target_compile_definitions(wui-module PRIVATE QT_STATICPLUGIN)
endif()

if(NOT EMSCRIPTEN)
    qore_install_qml_module(wui-module Wui)
endif()
