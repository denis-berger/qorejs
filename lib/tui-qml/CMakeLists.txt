# TuiQml: the look of the widgets of Tui once more, in QML and as a skin (DefaultSkin.qml). It draws the
# same as the C++ (tests/tui/test-tui-skin-twins.js) and is there to be copied and changed.
file(GLOB TUIQML_FILES RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.qml" "${CMAKE_CURRENT_SOURCE_DIR}/*.js")

# STATIC and linked into qorejs under EMSCRIPTEN, as lib/wui is (see there).
if(EMSCRIPTEN)
    qt_add_library(tuiqml-module STATIC)
else()
    qt_add_library(tuiqml-module SHARED)
endif()
qt_add_qml_module(tuiqml-module
    URI TuiQml
    VERSION 1.0
    PLUGIN_TARGET tuiqml-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/TuiQml
    QML_FILES ${TUIQML_FILES}
)
if(EMSCRIPTEN)
    target_compile_definitions(tuiqml-module PRIVATE QT_STATICPLUGIN)
else()
    qore_install_qml_module(tuiqml-module TuiQml)
endif()
