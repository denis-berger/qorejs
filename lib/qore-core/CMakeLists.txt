# ----------------------------------------------------------------------------
# qore-core — the runtime primitives shared by the qorejs host and the
# qt-bindings layer: event tracker, promise glue, timers, exit, require/ESM
# loaders, signal handler, the script runners, and Worker threads.
#
# Depends only on Qt (Core + Qml). It knows NOTHING about qt-bindings — a
# Worker thread registers bindings through the injected `JsWorker::s_registrar`
# hook (set by the host app), which keeps the dependency edge one-directional
# (qt-bindings -> qore-core, never back).
# ----------------------------------------------------------------------------
file(GLOB QORE_CORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

add_library(qore-core STATIC ${QORE_CORE_SOURCES})
target_include_directories(qore-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qore-core PUBLIC Qt6::Core Qt6::Qml)
# Statically linked into both the qorejs executable AND each dlopen'd Qore.*
# binding plugin (.so), so the objects must be position-independent. Only
# EventTracker is used across the plugin boundary; the duplicate code is benign
# (non-virtual, identical layout — ELF symbol interposition picks one copy).
set_target_properties(qore-core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(qore-core PRIVATE -Wall -Wextra -Wpedantic)
