# ----------------------------------------------------------------------------
# qorejs — the interpreter binary. Ties the runtime core to the qt-bindings
# layer (main.cpp + engine-setup.cpp are the host wiring) and imports the Tui
# plugin at runtime. Links both libs; sets the Worker binding registrar.
# ----------------------------------------------------------------------------
file(GLOB QOREJS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

add_executable(qorejs ${QOREJS_SOURCES})
# Emit to the build root (build/qorejs) — tests, examples and docs reference it.
set_target_properties(qorejs PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_link_libraries(qorejs PRIVATE qore-core qt-bindings)
target_compile_definitions(qorejs PRIVATE QOREJS_VERSION="${PROJECT_VERSION}")
target_compile_options(qorejs PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS qorejs RUNTIME DESTINATION bin)
