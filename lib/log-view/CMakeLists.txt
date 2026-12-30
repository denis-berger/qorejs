# `import LogView`: pure QML over `Tui` and `Log`, for any QML host that has both. Links neither.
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
qore_install_qml_module(logview-module LogView)
