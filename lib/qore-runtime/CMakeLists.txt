# ----------------------------------------------------------------------------
# qore-runtime — the embeddable host-wiring layer AND the home of qorejs's host
# machinery (require/ESM loaders, runners, timers, exit, signal-handler, native
# dlopen loader, Worker threads). It is the one target that knows BOTH
# libqore-core.so (the shared plugin contract: event-tracker, promise, ...) and
# qt-bindings (the Qt class globals), and ties them onto a QQmlEngine via
# installRuntimeOn() / makeRuntime(). Any host (the qorejs CLI, a third-party Qt
# app embedding a REPL, ...) links this to get a fully wired engine. Keeping it
# a separate lib lets an embedder reuse the wiring without pulling in
# app/qorejs's main().
#
# STATIC and host-only: nothing here is linked by dlopen'd plugins (it is
# absent under qoreml/stock qml). Plugin-facing surfaces live in libqore-core.so.
#
# Dependency DAG: qore-runtime -> { qt-bindings -> libqore-core.so }. No cycle.
# ----------------------------------------------------------------------------
file(GLOB QORE_RUNTIME_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

qt_add_library(qore-runtime STATIC ${QORE_RUNTIME_SOURCES})
target_include_directories(qore-runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qore-runtime PUBLIC qore-core qt-bindings Qt6::Core Qt6::Qml)
set_target_properties(qore-runtime PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Relative path from the installed binary's dir to the QML modules, so qorejs
# discovers a self-contained `cmake --install --prefix` layout (see
# addHostImportPaths). Under /usr this is Qt's own qml dir (already on the
# import path) — a harmless duplicate there.
target_compile_definitions(qore-runtime PRIVATE
    QOREJS_QML_RELDIR="${QOREJS_QML_RELDIR}"
    QOREJS_JS_RELDIR="${QOREJS_JS_RELDIR}")
target_compile_options(qore-runtime PRIVATE -Wall -Wextra -Wpedantic)
