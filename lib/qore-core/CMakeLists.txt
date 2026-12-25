# ----------------------------------------------------------------------------
# qore-core (SHARED → libqore-core.so) — the plugin contract: the ONE qorejs
# core surface a dlopen'd Qore.* binding plugin is allowed to depend on.
#
# Contents:
#   - event-tracker : async refcount / auto-quit (EventTracker, passed by ptr)
#   - promise       : signalToPromise / promise construction wired to tracker
#   - hard-exit.h   : header-only sentinel shared by qt-bindings (throws) and
#                     runner (catches) — no object code
#   - js-call       : evaluate/import/call JS from C++, telling thrown from returned
#   - js-args       : a wrapper's engine, port and byte arguments from JS
#   - js-io-device, register-util : (absorbed from the former qt-bindings-base)
#                     the enum-mirror base + enum-copy helper reused by both the
#                     in-binary bindings and every plugin entrypoint.
#
# Qt-only deps → loads in any host (qorejs, qoreml, stock qml). Plugins link this
# instead of embedding the objects; the qorejs binary links it via qore-runtime.
# Host machinery (require/worker/runner/...) deliberately does NOT live here —
# it is host-only and lives in qore-runtime.
# ----------------------------------------------------------------------------
file(GLOB QORE_CORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

# WebAssembly is static-only (shared wasm libs are a 6.12 tech preview) — fold
# qore-core into the binary there. Desktop/embedded keeps the SHARED plugin
# contract (libqore-core.so).
if(EMSCRIPTEN)
    qt_add_library(qore-core STATIC ${QORE_CORE_SOURCES})
else()
    qt_add_library(qore-core SHARED ${QORE_CORE_SOURCES})
endif()
target_include_directories(qore-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qore-core PUBLIC Qt6::Core Qt6::Qml)
target_compile_options(qore-core PRIVATE -Wall -Wextra -Wpedantic)

# Installed to the standard lib dir so both the qorejs binary (in bin) and the
# Qore.* plugins (under the QML import dir) resolve it via the loader search
# path — same mechanism by which Qt's own libs are found.
if(NOT EMSCRIPTEN)
    install(TARGETS qore-core
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
