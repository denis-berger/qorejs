# ----------------------------------------------------------------------------
# CliWeb — the web projection of a CLI core (plans/done/024-cli-wui.md), as a pure-QML
# composition over the `Wui` widget world. Zero C++: it ships only CliView.qml
# (`import Wui`), the same packaging as LogView (over Tui+Log). The served
# document builds its own cli.js core (a QJSValue never crosses session
# engines) and hands it to CliView, which drives only the model layer
# (exec/subscribe — never the line grammar). Loadable by any QML host that has
# Wui on its import path.
# ----------------------------------------------------------------------------
file(GLOB CLIWEB_FILES RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.qml")
# Browser-side assets (plans/020-wui.md §9.14): embedded at :/qt/qml/CliWeb/web/,
# which `qorejs --serve-web` serves at /_qore/mod/CliWeb/ — only a module's
# `web/` folder is ever served, never its QML.
file(GLOB CLIWEB_WEB RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/web/*")

# STATIC and linked into qorejs under EMSCRIPTEN, as lib/wui is (see there).
if(EMSCRIPTEN)
    qt_add_library(cliweb-module STATIC)
else()
    qt_add_library(cliweb-module SHARED)
endif()
qt_add_qml_module(cliweb-module
    URI CliWeb
    VERSION 1.0
    PLUGIN_TARGET cliweb-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/CliWeb
    QML_FILES ${CLIWEB_FILES}
    RESOURCES ${CLIWEB_WEB}
)
if(EMSCRIPTEN)
    target_compile_definitions(cliweb-module PRIVATE QT_STATICPLUGIN)
else()
    qore_install_qml_module(cliweb-module CliWeb)
endif()
