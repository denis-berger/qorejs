# ----------------------------------------------------------------------------
# qore-runtime — the embeddable host-wiring layer. It is the one target that
# knows BOTH qore-core (runtime primitives) and qt-bindings (the Qt class
# globals), and ties them onto a QQmlEngine via installRuntimeOn() /
# makeRuntime(). Any host (the qorejs CLI, a third-party Qt app embedding a
# REPL, ...) links this to get a fully wired engine; it also sets the Worker
# binding registrar. Keeping it a separate lib lets an embedder reuse the
# wiring without pulling in app/qorejs's main().
#
# Dependency DAG: qore-runtime -> { qt-bindings -> qore-core }. No cycle.
# ----------------------------------------------------------------------------
file(GLOB QORE_RUNTIME_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

add_library(qore-runtime STATIC ${QORE_RUNTIME_SOURCES})
target_include_directories(qore-runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qore-runtime PUBLIC qore-core qt-bindings Qt6::Core Qt6::Qml)
set_target_properties(qore-runtime PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(qore-runtime PRIVATE -Wall -Wextra -Wpedantic)
