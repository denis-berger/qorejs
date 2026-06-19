cmake_minimum_required(VERSION 3.21)
project(qorejs
    LANGUAGES CXX
    VERSION 0.11.0
    DESCRIPTION "Qt6 JavaScript & QML runtime for embedded Linux scripting"
    HOMEPAGE_URL "https://github.com/denis-berger/qorejs")

# Package metadata / branding
set(QOREJS_VENDOR "Den's Designs (DD)")
set(CPACK_PACKAGE_VENDOR "${QOREJS_VENDOR}")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Qml Network DBus Sql)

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

# Tui (terminal widget set) and TuiQml (default-skin QML) plugins each own their
# build description. See src/tui/CMakeLists.txt and src/tui-qml/CMakeLists.txt.
add_subdirectory(src/tui)
add_subdirectory(src/tui-qml)

# ----------------------------------------------------------------------------
# qorejs — the interpreter binary. Imports the Tui plugin at runtime.
# Sources are globbed: every `src/*.cpp` (minus qoreml's own main) plus the
# qt-bindings. Headers are globbed alongside so they surface in IDE indexes.
# ----------------------------------------------------------------------------
file(GLOB QOREJS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")
list(REMOVE_ITEM QOREJS_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/qoreml-main.cpp")
file(GLOB QOREJS_BINDING_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/qt-bindings/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/qt-bindings/*.h")
add_executable(qorejs ${QOREJS_SOURCES} ${QOREJS_BINDING_SOURCES})

target_include_directories(qorejs PRIVATE src)
target_link_libraries(qorejs PRIVATE Qt6::Core Qt6::Qml Qt6::Network Qt6::DBus Qt6::Sql)

target_compile_definitions(qorejs PRIVATE QOREJS_VERSION="${PROJECT_VERSION}")
target_compile_options(qorejs PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS qorejs RUNTIME DESTINATION bin)

# ----------------------------------------------------------------------------
# qoreml — minimal headless QtQml runtime (Qt core + QML only; no QtQuick/Gui).
# A bare QML host: loads a .qml and runs the loop. Knows nothing about TUI —
# `import Tui 1.0` (or any other non-QtQuick module) resolves via the standard
# QML import path / -I / $QML_IMPORT_PATH, same as the stock `qml` tool but
# without the GUI stack.
# ----------------------------------------------------------------------------
add_executable(qoreml src/qoreml-main.cpp)
target_compile_definitions(qoreml PRIVATE QOREML_VERSION="${PROJECT_VERSION}")
target_link_libraries(qoreml PRIVATE Qt6::Core Qt6::Qml)
target_compile_options(qoreml PRIVATE -Wall -Wextra -Wpedantic)
install(TARGETS qoreml RUNTIME DESTINATION bin)
