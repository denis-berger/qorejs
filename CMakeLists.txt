cmake_minimum_required(VERSION 3.21)
project(qorejs
    LANGUAGES CXX
    VERSION 0.15.1
    DESCRIPTION "Qt6 JavaScript & QML runtime for embedded Linux scripting"
    HOMEPAGE_URL "https://github.com/denis-berger/qorejs")

# Package metadata / branding
set(QOREJS_VENDOR "Den's Designs (DD)")
set(CPACK_PACKAGE_VENDOR "${QOREJS_VENDOR}")

# ccache — wrap the compile when available. find_program guards absence (a
# lean cross toolchain may ship none); QOREJS_CCACHE=OFF disables explicitly
# (e.g. when Buildroot already wraps its own ccache, to avoid double-nesting).
option(QOREJS_CCACHE "Use ccache as the C++ compiler launcher when found" ON)
if(QOREJS_CCACHE)
    find_program(CCACHE_PROGRAM ccache)
    if(CCACHE_PROGRAM)
        set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
        message(STATUS "ccache enabled: ${CCACHE_PROGRAM}")
    endif()
endif()

# IDE QML tooling: let Qt Creator's QML language server (qmlls) and the legacy
# QmlJS code model resolve `import Tui` / `import TuiQml` against the built
# plugins under <build>/qml. QT_QML_GENERATE_QMLLS_INI emits .qmlls.ini files
# (Qt 6.8+); QML_IMPORT_PATH is the cache var the editor reads for extra paths.
# (The Qore singletons — Sys/Crypto/Bytes — now ship in the lib/qore-qml plugin
# with a qmldir, so `import Qore` resolves them statically; the imperative
# async Qore types (Process, TcpSocket, ...) still don't.)
set(QT_QML_GENERATE_QMLLS_INI ON)
set(QML_IMPORT_PATH "${CMAKE_BINARY_DIR}/qml" CACHE STRING "Extra QML import paths for the IDE" FORCE)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)

# libqore-core.so is a runtime dependency (NEEDED entry) of the qorejs binary,
# the embed examples, and any Qore.* plugin that references an out-of-line
# qore-core symbol (e.g. Qore.Network; Sql/DBus don't, dropped by --as-needed).
# Under a /usr prefix it's already on the default ld.so search path; this RPATH
# lets a non-/usr / non-ldconfig'd install prefix resolve it without
# LD_LIBRARY_PATH too. Skipped under /usr, where it would only repeat the
# default path (and Debian policy forbids it). The $ORIGIN entries added by
# qt_standard_project_setup / qore_install_qml_module cover `--prefix X`.
if(NOT CMAKE_INSTALL_PREFIX STREQUAL "/usr")
    list(APPEND CMAKE_INSTALL_RPATH "${CMAKE_INSTALL_FULL_LIBDIR}")
endif()
# A Qt outside the system lib dirs (e.g. /opt/Qt/6.12.0) stays on the installed
# RPATH, so the install doesn't fall back to an older system Qt. System dirs
# (the Buildroot case) are implicit and never added.
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH ON)

# Optional Qore.* binding plugins. Each is a self-contained dlopen'd `.so`
# (QML door + `require('qore:<name>')` JS door); the qorejs binary never links
# them. The option gates whether the plugin is BUILT/INSTALLED (and whether its
# Qt module is even required) — not whether the binary links it (it doesn't).
# A minimal image can switch these OFF and ship only Core+Qml.
option(QOREJS_BUILD_NETWORK "Build the Qore.Network binding plugin (Qt6::Network)" ON)
option(QOREJS_BUILD_SQL     "Build the Qore.Sql binding plugin (Qt6::Sql)"         ON)
option(QOREJS_BUILD_DBUS    "Build the Qore.DBus binding plugin (Qt6::DBus)"       ON)
option(QOREJS_BUILD_SERIAL  "Build the Qore.Serial binding plugin (Qt6::SerialPort)" ON)
option(QOREJS_BUILD_HTTPSERVER "Build the Qore.HttpServer binding plugin (Qt6::HttpServer)" ON)
option(QOREJS_BUILD_LOGNET  "Build the network log sink (QoreLog::Net, import Log.Net, require('qore:lognet'); Qt6::Network)" ON)
# JLink has NO build-time dependency on SEGGER's libjlinkarm.so — it is dlopen'd
# at runtime (plans/done/022-rtt-terminal.md §D3), so this can default ON safely: the
# build succeeds on a machine that has never seen SEGGER software, and the
# plugin's TCP/openocd transport works fully there.
option(QOREJS_BUILD_JLINK   "Build the Qore.JLink RTT binding plugin (Qt6::Network; libjlinkarm dlopen'd at runtime)" ON)
option(QOREJS_BUILD_BLUETOOTH "Build the Qore.Bluetooth BLE central plugin (Qt6::Bluetooth)" ON)
option(QOREJS_BUILD_EXAMPLES "Build the C++ embedding examples (examples/embed)"   ON)

# WebAssembly spike build (plans/027-wui-local-home.md §8.1): static-only target
# set. The dlopen'd Qore.* plugins are desktop / embedded-Linux only, so of the
# modules only those that can be linked in are built. The binary itself links
# Network+WebSockets for the builtin 'qore:httpserver' WebSocket client
# (native-bindings.cpp registerBuiltin — see app/qorejs/wasm-mode.cpp).
if(EMSCRIPTEN)
    foreach(_opt NETWORK SQL DBUS SERIAL HTTPSERVER LOGNET JLINK BLUETOOTH EXAMPLES)
        if(QOREJS_BUILD_${_opt})
            message(STATUS "EMSCRIPTEN: forcing QOREJS_BUILD_${_opt} OFF (static-only target set)")
            set(QOREJS_BUILD_${_opt} OFF)
        endif()
    endforeach()
endif()

# Core+Qml are always required; optional Qt modules are pulled in only for the
# plugins that are enabled, so a lean build needn't have them installed.
set(QOREJS_QT_COMPONENTS Core Qml)
if(EMSCRIPTEN)
    # The binary links these itself under wasm (the builtin WebSocket client).
    # Appended AFTER the `set` above — before it, the list was silently reset.
    list(APPEND QOREJS_QT_COMPONENTS Network WebSockets)
endif()
if(QOREJS_BUILD_NETWORK OR QOREJS_BUILD_LOGNET OR QOREJS_BUILD_JLINK)
    list(APPEND QOREJS_QT_COMPONENTS Network)
endif()
if(QOREJS_BUILD_SQL)
    list(APPEND QOREJS_QT_COMPONENTS Sql)
endif()
if(QOREJS_BUILD_DBUS)
    list(APPEND QOREJS_QT_COMPONENTS DBus)
endif()
if(QOREJS_BUILD_SERIAL)
    list(APPEND QOREJS_QT_COMPONENTS SerialPort)
endif()
if(QOREJS_BUILD_HTTPSERVER)
    list(APPEND QOREJS_QT_COMPONENTS HttpServer WebSockets)
endif()
if(QOREJS_BUILD_BLUETOOTH)
    list(APPEND QOREJS_QT_COMPONENTS Bluetooth DBus)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS ${QOREJS_QT_COMPONENTS})

qt_standard_project_setup(REQUIRES 6.5)

# Yoga (flexbox layout engine) — static lib from libyoga-dev. Only the TUI
# module uses it. For WebAssembly it comes from packaging/yoga-wasm.sh, and
# without it that build has no TUI (plans/035-tui-in-browser.md, D5).
if(EMSCRIPTEN)
    set(QOREJS_WASM_YOGA "${CMAKE_BINARY_DIR}/yoga" CACHE PATH "What packaging/yoga-wasm.sh made")
    find_path(YOGA_INCLUDE_DIR NAMES yoga/Yoga.h PATHS "${QOREJS_WASM_YOGA}/include"
              NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
    find_library(YOGA_LIBRARY NAMES yogacore PATHS "${QOREJS_WASM_YOGA}/lib"
                 NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
else()
    find_path(YOGA_INCLUDE_DIR NAMES yoga/Yoga.h)
    find_library(YOGA_LIBRARY NAMES yogacore)
endif()
set(QOREJS_TUI ON)
if(EMSCRIPTEN AND NOT (YOGA_INCLUDE_DIR AND YOGA_LIBRARY))
    set(QOREJS_TUI OFF)
    message(STATUS "EMSCRIPTEN: no Yoga in ${QOREJS_WASM_YOGA}, so no TUI (packaging/yoga-wasm.sh builds it)")
endif()

# Where the QML modules (Tui, Qore, Qore.*) install. RELATIVE so a
# `cmake --install --prefix X` is self-contained — an absolute default (Qt's own
# qml dir, as the old qtpaths6 query returned) ignores --prefix and needs root to
# write into. Under a /usr prefix `<prefix>/<libdir>/qt6/qml` == Qt's
# QT_INSTALL_QML, so the engine's default import path still finds them: no
# behavioral change for the system/Buildroot target. qorejs additionally adds
# <exe-dir>/../<libdir>/qt6/qml at runtime (QOREJS_QML_RELDIR below), so a
# non-/usr prefix is discovered without QML_IMPORT_PATH. Overridable by packagers
# whose Qt layout differs.
set(QML_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/qt6/qml" CACHE PATH
    "Install dir for QML modules (relative to prefix -> relocatable).")

# Path from the installed binary's dir to the QML modules, compiled into
# qore-runtime and qoreml, which add it as an import path for self-contained prefix
# installs (see addHostImportPaths). Tied to CMAKE_INSTALL_LIBDIR, not the
# overridable QML_INSTALL_DIR — if you point QML_INSTALL_DIR at an absolute path,
# set QML_IMPORT_PATH at runtime instead.
set(QOREJS_QML_RELDIR "${CMAKE_INSTALL_LIBDIR}/qt6/qml")
include(cmake/qml-install.cmake)   # qore_install_qml_module()

# Where the shipped JS modules (lib/test.js, lib/cli.js, ...) install, relative
# to the prefix. Plain `lib/`, not the multiarch libdir: JS is arch-independent,
# and under /usr this is the documented default search dir /usr/lib/qorejs/js.
# They land in a `qorejs/` subdir so the deployed name is namespaced:
# require("qorejs/cli") (plans/018-hierarchical-cli.md #4). qorejs also searches
# <exe-dir>/../${QOREJS_JS_RELDIR}, so any --prefix is self-contained.
set(QOREJS_JS_RELDIR "lib/qorejs/js")
install(FILES lib/test.js lib/qr.js
              lib/cli.js lib/cli-tui.qml lib/cli-view.qml lib/cli-width.qml lib/modal-host.js lib/prompt-line.js   # what cli.js loads
        DESTINATION "${QOREJS_JS_RELDIR}/qorejs")
if(QOREJS_BUILD_DBUS)   # they require() qore:dbus
    install(FILES lib/bluez-common.js lib/bluez-advertisement.js lib/bluez-gatt.js lib/bluez-agent.js
            DESTINATION "${QOREJS_JS_RELDIR}/qorejs")
endif()

# Source tree is split into libraries (lib/) and executables (app/), each a
# self-contained target owning its own CMakeLists. Dependencies form a DAG:
#   libqore-core.so (SHARED, the plugin contract: event-tracker + promise +
#     the former qt-bindings-base) is the ONE core surface a dlopen'd Qore.*
#     plugin may touch — Qt-only deps, so it loads in any host.
#   app/qorejs -> qore-runtime (STATIC: host machinery + wiring) -> qt-bindings
#     -> libqore-core.so.  Host machinery (require/worker/runner/...) lives in
#     qore-runtime, never linked by plugins (absent under qoreml/stock qml).
#   app/qoreml -> Qt only; lib/qore-qml, lib/log, lib/tui, lib/tui-qml are
#     standalone QML plugins (pure QtCore+Qml, importable by any host).
# Libraries are listed before the apps that consume them.
add_subdirectory(lib/qore-core)
add_subdirectory(lib/qt-bindings)
add_subdirectory(lib/qore-runtime)
# Host-portable QML modules: SHARED plugins on desktop, STATIC (linked into
# the qorejs executable) under EMSCRIPTEN, so the Sys/Fs/.../Log globals exist
# in the browser too (plans/027-wui-local-home.md §3.A milestone C).
add_subdirectory(lib/qore-qml)
# QoreLog: libqorelog + `Log` QML module; the network sink follows LOGNET.
set(QORELOG_BUILD_NET ${QOREJS_BUILD_LOGNET})   # normal var overrides the option (CMP0077)
add_subdirectory(lib/log)
add_subdirectory(lib/keyed-list)  # header only, for lib/tui and lib/wui
# Everything in this block is a SHARED plugin that the wasm host can't load (no
# dlopen). What it links instead is built after the block (STATIC under wasm).
if(NOT EMSCRIPTEN)
if(QOREJS_BUILD_NETWORK)
    add_subdirectory(lib/qt-bindings/network)
endif()
if(QOREJS_BUILD_SQL)
    add_subdirectory(lib/qt-bindings/sql)
endif()
if(QOREJS_BUILD_DBUS)
    add_subdirectory(lib/qt-bindings/dbus)
endif()
if(QOREJS_BUILD_SERIAL)
    add_subdirectory(lib/qt-bindings/serial)
endif()
if(QOREJS_BUILD_HTTPSERVER)
    add_subdirectory(lib/qt-bindings/httpserver)
endif()
if(QOREJS_BUILD_LOGNET)
    add_subdirectory(lib/qt-bindings/lognet)   # qore:lognet shim — links QoreLog::Net
endif()
if(QOREJS_BUILD_JLINK)
    add_subdirectory(lib/qt-bindings/jlink)
endif()
if(QOREJS_BUILD_BLUETOOTH)
    add_subdirectory(lib/qt-bindings/bluetooth)
endif()
endif()
if(QOREJS_TUI)
    add_subdirectory(lib/tui)
    add_subdirectory(lib/tui-qml)
endif()
if(NOT EMSCRIPTEN)
    add_subdirectory(lib/log-view)  # pure-QML log viewer over Tui + Log (no C++)
endif()
# Wui builds both ways: SHARED QML plugin on desktop, STATIC (linked into the
# qorejs executable) under EMSCRIPTEN — documents rendered without a server, §8.2.
add_subdirectory(lib/wui)       # web-UI widget world (plans/020-wui.md), pure Core+Qml
add_subdirectory(lib/cli-web)   # pure-QML web projection of a CLI core (plans/done/024-cli-wui.md), both ways, too
add_subdirectory(app/qorejs)
add_subdirectory(app/qorejs-ca)
if(EMSCRIPTEN)
    add_subdirectory(site)      # the demo page, static files (plans/034-wui-github-pages.md)
endif()
if(NOT EMSCRIPTEN)
    add_subdirectory(app/qoreml)
endif()
if(QOREJS_BUILD_EXAMPLES)
    add_subdirectory(examples/embed)
endif()

# Non-compiled files surfaced in the IDE project tree only (Qt Creator shows
# anything listed as a target's SOURCES). This target builds nothing.
file(GLOB_RECURSE QOREJS_TEST_FILES    CONFIGURE_DEPENDS tests/*.js tests/*.qml tests/*.mjs tests/*.sh)
file(GLOB_RECURSE QOREJS_EXAMPLE_FILES CONFIGURE_DEPENDS examples/*.js examples/*.qml examples/*.mjs)
file(GLOB_RECURSE QOREJS_DOC_FILES     CONFIGURE_DEPENDS docs/*.md plans/*.md)
file(GLOB          QOREJS_ROOT_DOCS    CONFIGURE_DEPENDS *.md)

add_custom_target(qorejs-aux-files SOURCES
    ${QOREJS_TEST_FILES}
    ${QOREJS_EXAMPLE_FILES}
    ${QOREJS_DOC_FILES}
    ${QOREJS_ROOT_DOCS})

# `cpack` -> qorejs_<version>_<arch>.deb. Last: it snapshots the settings above.
if(NOT EMSCRIPTEN)
    include(cmake/packaging.cmake)
endif()
