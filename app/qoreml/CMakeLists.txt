# ----------------------------------------------------------------------------
# qoreml — minimal headless QtQml runtime (Qt core + QML only; no QtQuick/Gui).
# A bare QML host: loads a .qml and runs the loop. Knows nothing about TUI or
# the qorejs bindings — `import Tui` (or any non-QtQuick module) resolves via the
# modules beside it / the standard QML import path / -I / $QML_IMPORT_PATH. Links
# only Qt Core + Qml.
# ----------------------------------------------------------------------------
add_executable(qoreml qoreml-main.cpp)
# Emit to the build root (build/qoreml) — matches qorejs and existing tooling.
set_target_properties(qoreml PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_compile_definitions(qoreml PRIVATE
    QOREML_VERSION="${PROJECT_VERSION}"
    QOREML_QML_RELDIR="${QOREJS_QML_RELDIR}")
target_link_libraries(qoreml PRIVATE Qt6::Core Qt6::Qml)
target_compile_options(qoreml PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS qoreml RUNTIME DESTINATION bin)
