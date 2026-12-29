# The host layer: ties qore-core and the Qt bindings onto a QQmlEngine (installRuntimeOn(),
# makeRuntime()), for qorejs and for programs that embed it (examples/embed/). STATIC, and never linked
# by a plugin: what those may use is in qore-core.
file(GLOB QORE_RUNTIME_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

qt_add_library(qore-runtime STATIC ${QORE_RUNTIME_SOURCES})
target_include_directories(qore-runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qore-runtime PUBLIC qore-core qt-bindings Qt6::Core Qt6::Qml)
set_target_properties(qore-runtime PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Where addHostImportPaths() and moduleSearchDirs() find the files of an install.
target_compile_definitions(qore-runtime PRIVATE
    QOREJS_QML_RELDIR="${QOREJS_QML_RELDIR}"
    QOREJS_JS_RELDIR="${QOREJS_JS_RELDIR}")
target_compile_options(qore-runtime PRIVATE -Wall -Wextra -Wpedantic)
