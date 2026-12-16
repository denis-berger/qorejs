# ----------------------------------------------------------------------------
# Wui — the web-UI widget world (plans/wui.md): `import Wui` gives HTML
# elements as QML types, rendered by a BROWSER over a WebSocket. Like Tui it is
# a standalone, host-agnostic QML plugin — pure Core+Qml, zero qore-core, zero
# QtQuick, and it does not link Qore.HttpServer either: Page talks to a
# duck-typed `channel` object (see wui-page.h).
#
# One C++ base (WuiElement, registered as `Element`) + Page + the sync core;
# every other element is a tiny generated .qml file under elements/, written by
# codegen.js from wui-schema.json — the same table the sync core reads at run
# time (embedded below) and sends to the browser.
# ----------------------------------------------------------------------------
file(GLOB WUI_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
# capabilities/ holds the hand-written capability elements (Clipboard, …,
# plans/wui.md §9.12a) — QML over Element like the generated ones, but not
# codegen's; their browser half is web/capabilities.js, served at
# /_qore/mod/Wui/ (§9.14).
file(GLOB WUI_ELEMENTS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/elements/*.qml"
    "${CMAKE_CURRENT_SOURCE_DIR}/capabilities/*.qml")
file(GLOB WUI_WEB RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/web/*")
# Element files are QML types named after the file; they sit in a subdirectory
# of the source tree but must be top-level types of the module.
foreach(f IN LISTS WUI_ELEMENTS)
    get_filename_component(alias "${f}" NAME)
    set_source_files_properties("${f}" PROPERTIES QT_RESOURCE_ALIAS "${alias}")
endforeach()

# Under EMSCRIPTEN (plans/wui-local-home.md §8.2) the module is STATIC and
# linked into the qorejs executable — no dlopen in a browser tab. A STATIC
# qt_add_qml_module builds a <plugin>init object library (Q_IMPORT_PLUGIN) that
# propagates as a usage requirement, so a plain target_link_libraries on the
# exe suffices; `import Wui` then resolves from the static plugin instance.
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
target_link_libraries(wui-module PRIVATE Qt6::Core Qt6::Qml)
target_compile_options(wui-module PRIVATE -Wall -Wextra -Wpedantic)
if(EMSCRIPTEN)
    # Qt adds QT_STATICPLUGIN only inside qt6_add_plugin (Qt6CoreMacros), which
    # qt_add_qml_module skips when PLUGIN_TARGET is the pre-created backing
    # target. Without it moc emits the DYNAMIC plugin entry points and the
    # init object's Q_IMPORT_PLUGIN(WuiPlugin) can't link.
    target_compile_definitions(wui-module PRIVATE QT_STATICPLUGIN)
endif()

if(NOT EMSCRIPTEN)
    install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/Wui/"
            DESTINATION "${QML_INSTALL_DIR}/Wui"
            PATTERN "*.qrc" EXCLUDE)
endif()
