# ----------------------------------------------------------------------------
# qorejs — the interpreter binary. main.cpp drives the run modes; the engine
# wiring lives in the reusable qore-runtime lib (installRuntimeOn/makeRuntime),
# which transitively pulls in qore-core + qt-bindings. Imports the Tui plugin
# at runtime.
# ----------------------------------------------------------------------------
file(GLOB QOREJS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

add_executable(qorejs ${QOREJS_SOURCES})
# Emit to the build root (build/qorejs) — tests, examples and docs reference it.
set_target_properties(qorejs PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_link_libraries(qorejs PRIVATE qore-runtime)
target_compile_definitions(qorejs PRIVATE QOREJS_VERSION="${PROJECT_VERSION}")
target_compile_options(qorejs PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS qorejs RUNTIME DESTINATION bin)
