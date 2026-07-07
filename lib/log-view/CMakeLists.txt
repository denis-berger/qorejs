# ----------------------------------------------------------------------------
# LogView — a level-colored terminal log viewer, as a pure-QML composition over
# the `Tui` widget set bound to the `Log` ring buffer. Zero C++: it ships only
# LogView.qml (`import Tui` + `import Log`), so it needs NO cross-plugin C++
# linkage — Tui renders it, Log feeds it via the `Log.logged` change signal +
# `Log.history()`. Same packaging as `TuiQml` (the default skin). Loadable by
# any QML host that has Tui + Log on its import path (qorejs, qoreml, qml).
# ----------------------------------------------------------------------------
file(GLOB LOGVIEW_FILES RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.qml")

qt_add_library(logview-module SHARED)
qt_add_qml_module(logview-module
    URI LogView
    VERSION 1.0
    PLUGIN_TARGET logview-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/LogView
    QML_FILES ${LOGVIEW_FILES}
)
install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/LogView/"
        DESTINATION "${QML_INSTALL_DIR}/LogView"
        PATTERN "*.qrc" EXCLUDE)
