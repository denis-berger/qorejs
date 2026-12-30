cmake_minimum_required(VERSION 3.21)
project(qorejs
    LANGUAGES CXX
    VERSION 0.15.2
    DESCRIPTION "Qt6 JavaScript & QML runtime for embedded Linux scripting"
    HOMEPAGE_URL "https://github.com/denis-berger/qorejs")

set(QOREJS_VENDOR "Den's Designs (DD)")
set(CPACK_PACKAGE_VENDOR "${QOREJS_VENDOR}")

# OFF where the build has a ccache of its own around the compiler, as Buildroot can.
option(QOREJS_CCACHE "Use ccache as the C++ compiler launcher when found" ON)
if(QOREJS_CCACHE)
    find_program(CCACHE_PROGRAM ccache)
    if(CCACHE_PROGRAM)
        set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
        message(STATUS "ccache enabled: ${CCACHE_PROGRAM}")
    endif()
endif()

# For the QML support of an editor: qmlls reads .qmlls.ini (Qt 6.8), Qt Creator's own code model
# the cache variable.
set(QT_QML_GENERATE_QMLLS_INI ON)
set(QML_IMPORT_PATH "${CMAKE_BINARY_DIR}/qml" CACHE STRING "Extra QML import paths for the IDE" FORCE)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
include(GNUInstallDirs)

# For a prefix that ld.so does not search: libqore-core.so is found without LD_LIBRARY_PATH.
# Under /usr it would only repeat the default, which Debian forbids. `--prefix X` has the
# $ORIGIN entries of qt_standard_project_setup and qore_install_qml_module.
if(NOT CMAKE_INSTALL_PREFIX STREQUAL "/usr")
    list(APPEND CMAKE_INSTALL_RPATH "${CMAKE_INSTALL_FULL_LIBDIR}")
endif()
# A Qt outside the system folders (/opt/Qt/6.12.0) stays on the RPATH, or an installed qorejs
# would take an older one of the system.
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH ON)

# The Qore.* plugins. The binary never links them: an option decides if one is built, and so if
# its Qt module is needed at all. All OFF is an image with Core and Qml only.
option(QOREJS_BUILD_NETWORK "Build the Qore.Network binding plugin (Qt6::Network)" ON)
option(QOREJS_BUILD_SQL     "Build the Qore.Sql binding plugin (Qt6::Sql)"         ON)
option(QOREJS_BUILD_DBUS    "Build the Qore.DBus binding plugin (Qt6::DBus)"       ON)
option(QOREJS_BUILD_SERIAL  "Build the Qore.Serial binding plugin (Qt6::SerialPort)" ON)
option(QOREJS_BUILD_HTTPSERVER "Build the Qore.HttpServer binding plugin (Qt6::HttpServer)" ON)
option(QOREJS_BUILD_LOGNET  "Build the network log sink (QoreLog::Net, import Log.Net, require('qore:lognet'); Qt6::Network)" ON)
# No SEGGER software is needed to build it: libjlinkarm.so is opened at run time, and its other
# transport, over TCP to openocd, does without (plans/done/022-rtt-terminal.md §D3).
option(QOREJS_BUILD_JLINK   "Build the Qore.JLink RTT binding plugin (Qt6::Network; libjlinkarm dlopen'd at runtime)" ON)
option(QOREJS_BUILD_BLUETOOTH "Build the Qore.Bluetooth BLE central plugin (Qt6::Bluetooth)" ON)
option(QOREJS_BUILD_EXAMPLES "Build the C++ embedding examples (examples/embed)"   ON)

# WebAssembly has no dlopen: no plugins. What the binary itself links instead, a WebSocket client
# as qore:httpserver, is in app/qorejs/wasm-mode.cpp (plans/027-wui-local-home.md §8.1).
if(EMSCRIPTEN)
    foreach(_opt NETWORK SQL DBUS SERIAL HTTPSERVER LOGNET JLINK BLUETOOTH EXAMPLES)
        if(QOREJS_BUILD_${_opt})
            message(STATUS "EMSCRIPTEN: forcing QOREJS_BUILD_${_opt} OFF (static-only target set)")
            set(QOREJS_BUILD_${_opt} OFF)
        endif()
    endforeach()
endif()

set(QOREJS_QT_COMPONENTS Core Qml)
if(EMSCRIPTEN)
    # For the WebSocket client in the binary.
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

# Yoga, the layout of Tui, a static library. For WebAssembly it comes from
# packaging/yoga-wasm.sh; without it that build has no TUI (plans/035-tui-in-browser.md, D5).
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

# Relative, so that `cmake --install --prefix X` is complete by itself: qorejs and qoreml add
# <exe-dir>/../QOREJS_QML_RELDIR to the import path (addHostImportPaths). Under /usr it is Qt's own
# folder. With an absolute QML_INSTALL_DIR elsewhere, QML_IMPORT_PATH has to name it at run time.
set(QML_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/qt6/qml" CACHE PATH
    "Install dir for QML modules (relative to prefix -> relocatable).")

set(QOREJS_QML_RELDIR "${CMAKE_INSTALL_LIBDIR}/qt6/qml")
include(cmake/qml-install.cmake)   # qore_install_qml_module()

# The shipped JS modules: require("qorejs/cli"). Not in the libdir of the architecture, since
# /usr/lib/qorejs/js is where qorejs looks by default, after <exe-dir>/../QOREJS_JS_RELDIR.
set(QOREJS_JS_RELDIR "lib/qorejs/js")
install(FILES lib/test.js lib/qr.js
              lib/cli.js lib/cli-tui.qml lib/cli-view.qml lib/cli-width.qml lib/modal-host.js lib/prompt-line.js   # what cli.js loads
        DESTINATION "${QOREJS_JS_RELDIR}/qorejs")
if(QOREJS_BUILD_DBUS)   # they require() qore:dbus
    install(FILES lib/bluez-common.js lib/bluez-advertisement.js lib/bluez-gatt.js lib/bluez-agent.js
            DESTINATION "${QOREJS_JS_RELDIR}/qorejs")
endif()

# Libraries first, then the programs that use them. What may link what is in CLAUDE.md:
#   app/qorejs -> qore-runtime (STATIC) -> qt-bindings -> libqore-core.so (SHARED) <- plugins
#   app/qoreml -> Qt only
add_subdirectory(lib/qore-core)
add_subdirectory(lib/qt-bindings)
add_subdirectory(lib/qore-runtime)
# Plugins on the desktop, static in the binary for WebAssembly: Sys, Fs, Log and the others are
# there in a browser as well.
add_subdirectory(lib/qore-qml)
set(QORELOG_BUILD_NET ${QOREJS_BUILD_LOGNET})   # normal var overrides the option (CMP0077)
add_subdirectory(lib/log)
add_subdirectory(lib/keyed-list)  # header only, for lib/tui and lib/wui
# Plugins only, which the wasm build cannot load.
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

# Builds nothing: it shows these files in the project tree of an IDE.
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
