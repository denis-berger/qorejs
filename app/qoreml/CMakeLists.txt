# qoreml: a QML host with Qt Core and QML only.
add_executable(qoreml qoreml-main.cpp)
# In the build root, beside qorejs.
set_target_properties(qoreml PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_compile_definitions(qoreml PRIVATE
    QOREML_VERSION="${PROJECT_VERSION}"
    QOREML_QML_RELDIR="${QOREJS_QML_RELDIR}")
target_link_libraries(qoreml PRIVATE Qt6::Core Qt6::Qml)
target_compile_options(qoreml PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS qoreml RUNTIME DESTINATION bin)
