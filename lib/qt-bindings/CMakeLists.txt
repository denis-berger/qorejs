# ----------------------------------------------------------------------------
# qt-bindings — the in-binary, Core+Qml-only JS-facing Qt class wrappers (QFile,
# QProcess, QTimer, QDir, ...) plus register-all.cpp (the base globals) and
# register-qml-bindings.cpp (the QtCore async types on the Qore QML URI). The
# optional Network/Sql/DBus bindings moved into dlopen'd Qore.* plugins
# (lib/qt-bindings/{network,sql,dbus}), so this no longer links those Qt modules.
#
# Depends on libqore-core.so (event-tracker; the enum-mirror base + enum-copy
# helper that used to be qt-bindings-base, now absorbed into the shared contract
# lib). The host app links this in; Worker threads reach it via the injected
# registrar hook.
# ----------------------------------------------------------------------------
file(GLOB QT_BINDINGS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")
# No QProcess on the Qt/WASM platform (see register-all.cpp's Q_OS_WASM guard).
if(EMSCRIPTEN)
    list(FILTER QT_BINDINGS_SOURCES EXCLUDE REGEX "js-process\\.(cpp|h)$")
endif()

qt_add_library(qt-bindings STATIC ${QT_BINDINGS_SOURCES})
# `lib` root resolves the header-only `#include "tui/input/key.h"` in js-keys.h
# (the JS Keys binding mirrors the Tui key enum). Headers only — the Tui plugin
# is NOT linked.
target_include_directories(qt-bindings PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE ${CMAKE_SOURCE_DIR}/lib)
target_link_libraries(qt-bindings PUBLIC
    qore-core Qt6::Core Qt6::Qml)
target_compile_options(qt-bindings PRIVATE -Wall -Wextra -Wpedantic)
