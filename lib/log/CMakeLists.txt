# ----------------------------------------------------------------------------
# log — host-portable `Log` QML module (structured logging: per-category
# filtering + a dispatch handler behind Qt's message-handler slot). Self-
# contained, pure QtCore+Qml — ZERO qore-core dependency — so ANY QML host
# (`qml`, `qmlscene`, qoreml, qorejs) can `import Log` and reach the `Log`
# singleton, exactly like the Tui / Qore plugins. NOT linked into the qorejs
# binary; qorejs aliases the singleton to a bare `Log` JS global via a
# throwaway `import Log` component (one backing object, two seams).
#
# The dispatch state (LogCore: handler, ring buffer, category registry) lives
# entirely in THIS shared object — one copy per process (the §2.1 static-lib
# win in plans/qml-logging.md), reached only through the QML singleton.
# ----------------------------------------------------------------------------
file(GLOB LOG_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

# STATIC under EMSCRIPTEN, linked into the qorejs executable (no dlopen in a
# browser tab) — same recipe as lib/wui/CMakeLists.txt, incl. QT_STATICPLUGIN.
if(EMSCRIPTEN)
    qt_add_library(log-module STATIC)
else()
    qt_add_library(log-module SHARED)
endif()
qt_add_qml_module(log-module
    URI Log
    VERSION 1.0
    PLUGIN_TARGET log-module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Log
    SOURCES ${LOG_SOURCES}
)
target_link_libraries(log-module PRIVATE Qt6::Core Qt6::Qml)
target_compile_options(log-module PRIVATE -Wall -Wextra -Wpedantic)
if(EMSCRIPTEN)
    target_compile_definitions(log-module PRIVATE QT_STATICPLUGIN)
endif()

# Install the loadable plugin + qmldir + .qmltypes into the QML import path so
# external hosts (qml/qmlscene/qoreml) can dlopen it.
if(NOT EMSCRIPTEN)
    install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/Log/"
            DESTINATION "${QML_INSTALL_DIR}/Log"
            PATTERN "*.qrc" EXCLUDE)
endif()
