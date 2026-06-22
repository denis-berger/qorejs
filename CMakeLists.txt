cmake_minimum_required(VERSION 3.21)
project(qorejs
    LANGUAGES CXX
    VERSION 0.11.0
    DESCRIPTION "Qt6 JavaScript & QML runtime for embedded Linux scripting"
    HOMEPAGE_URL "https://github.com/denis-berger/qorejs")

# Package metadata / branding
set(QOREJS_VENDOR "Den's Designs (DD)")
set(CPACK_PACKAGE_VENDOR "${QOREJS_VENDOR}")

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

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Qml Network DBus Sql SerialPort)

qt_standard_project_setup(REQUIRES 6.5)

# Yoga (flexbox layout engine) — static lib from libyoga-dev. Only the TUI
# module uses it.
find_path(YOGA_INCLUDE_DIR NAMES yoga/Yoga.h)
find_library(YOGA_LIBRARY NAMES yogacore)

# Where the Tui QML plugin is installed so external hosts (qml/qmlscene) and
# qorejs find it via the default QML import path. Defaults to Qt's QML dir.
if(NOT DEFINED QML_INSTALL_DIR)
    find_program(QTPATHS6_EXECUTABLE NAMES qtpaths6 qtpaths)
    if(QTPATHS6_EXECUTABLE)
        execute_process(COMMAND ${QTPATHS6_EXECUTABLE} --query QT_INSTALL_QML
                        OUTPUT_VARIABLE QML_INSTALL_DIR
                        OUTPUT_STRIP_TRAILING_WHITESPACE)
    endif()
    if(NOT QML_INSTALL_DIR)
        set(QML_INSTALL_DIR "${CMAKE_INSTALL_PREFIX}/lib/qml")
    endif()
endif()

# Source tree is split into libraries (lib/) and executables (app/), each a
# self-contained target owning its own CMakeLists. Dependencies form a DAG:
#   app/qorejs -> { qore-core, qt-bindings },  qt-bindings -> qore-core
#   app/qoreml -> Qt only;  lib/qore-qml, lib/tui, lib/tui-qml are standalone
#   QML plugins (pure QtCore+Qml, importable by any host).
# Libraries are listed before the apps that consume them.
add_subdirectory(lib/qore-core)
add_subdirectory(lib/qt-bindings-base)
add_subdirectory(lib/qt-bindings)
add_subdirectory(lib/qore-qml)
add_subdirectory(lib/qt-bindings/serial)
add_subdirectory(lib/tui)
add_subdirectory(lib/tui-qml)
add_subdirectory(app/qorejs)
add_subdirectory(app/qoreml)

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
