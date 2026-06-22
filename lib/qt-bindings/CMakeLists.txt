# ----------------------------------------------------------------------------
# qt-bindings — the JS-facing Qt class wrappers (QFile, QProcess, sockets, SQL,
# D-Bus, ...) plus register-all.cpp, the single source of truth for what's
# exposed as JS globals, and register-qml-bindings.cpp (the Qore QML URI).
#
# Depends on qore-core (event-tracker, worker). The host app links this in;
# Worker threads reach it via the injected registrar hook.
# ----------------------------------------------------------------------------
file(GLOB QT_BINDINGS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

add_library(qt-bindings STATIC ${QT_BINDINGS_SOURCES})
# `lib` root resolves the header-only `#include "tui/input/key.h"` in js-keys.h
# (the JS Keys binding mirrors the Tui key enum). Headers only — the Tui plugin
# is NOT linked.
target_include_directories(qt-bindings PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE ${CMAKE_SOURCE_DIR}/lib)
target_link_libraries(qt-bindings PUBLIC
    qore-core qt-bindings-base Qt6::Core Qt6::Qml Qt6::Network Qt6::DBus Qt6::Sql)
target_compile_options(qt-bindings PRIVATE -Wall -Wextra -Wpedantic)
