# ----------------------------------------------------------------------------
# TuiQml — the DEFAULT SKIN: pure-QML widget appearances built ON TOP of the Tui
# module. Zero C++: it ships only .qml files that `import Tui` and supply a
# widget's appearance (paint + measure via onPaintRequested, self-sizing via
# contentWidth/Height). DefaultSkin.qml is a `Tui.Skin` mapping each widget name
# to its QML appearance; the C++ types in `Tui` are the perf skin, and both draw
# the same (tests/tui/test-tui-skin-twins.js). Items that are no widgets with a
# look (Canvas/ScrollView/Terminal/…) have no twin. Loadable by any QML host.
# ----------------------------------------------------------------------------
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
