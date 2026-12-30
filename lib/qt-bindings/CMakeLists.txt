# The wrappers of QtCore's classes, linked into the program. Those that need another Qt module are
# plugins in the folders below.
file(GLOB QT_BINDINGS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
# Qt for WebAssembly has no QProcess.
if(EMSCRIPTEN)
    list(FILTER QT_BINDINGS_SOURCES EXCLUDE REGEX "js-process\\.(cpp|h)$")
endif()

qt_add_library(qt-bindings STATIC ${QT_BINDINGS_SOURCES})
# `lib` is for tui/input/key.h, a header without dependencies. Tui is not linked.
target_include_directories(qt-bindings PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE ${CMAKE_SOURCE_DIR}/lib)
target_link_libraries(qt-bindings PUBLIC
    qore-core Qt6::Core Qt6::Qml)
target_compile_options(qt-bindings PRIVATE -Wall -Wextra -Wpedantic)
