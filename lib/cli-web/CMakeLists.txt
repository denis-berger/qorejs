# CliWeb: a CLI core as a web page (docs/wui/cli-web.md), QML over Wui without any C++.
file(GLOB CLIWEB_FILES RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.qml")
# For the browser: `--serve-web` serves web/ at /_qore/mod/CliWeb/. Only that folder of a module is
# ever served, never its QML.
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
