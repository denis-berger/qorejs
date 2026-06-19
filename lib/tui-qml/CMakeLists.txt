# ----------------------------------------------------------------------------
# TuiQml — the DEFAULT SKIN: pure-QML widget appearances built ON TOP of the Tui
# module. Zero C++: it ships only .qml files that `import Tui` and supply a
# widget's appearance (paint + measure via onPaintRequested, self-sizing via
# contentWidth/Height). DefaultSkin.qml is a `Tui.Skin` mapping each widget name
# to its QML appearance; the C++ types in `Tui` are the perf skin. Coverage is
# partial by design — widgets without a twin (Canvas/ScrollView/Tree/…) keep
# their built-in C++ appearance. Loadable by any QML host.
# ----------------------------------------------------------------------------
file(GLOB TUIQML_FILES RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.qml")

qt_add_library(tuiqml-module SHARED)
qt_add_qml_module(tuiqml-module
    URI TuiQml
    VERSION 1.0
    PLUGIN_TARGET tuiqml-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/TuiQml
    QML_FILES ${TUIQML_FILES}
)
install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/TuiQml/"
        DESTINATION "${QML_INSTALL_DIR}/TuiQml"
        PATTERN "*.qrc" EXCLUDE)
