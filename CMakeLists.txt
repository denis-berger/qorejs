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

# ----------------------------------------------------------------------------
# Tui — standalone QML module (terminal widget set + Yoga layout).
# Self-contained: zero dependency on qorejs core. Built as a dynamically
# loadable QML plugin so ANY QML host (`qml`, `qmlscene`, qorejs) can
# `import Tui 1.0`. NOT linked into the qorejs binary.
# ----------------------------------------------------------------------------
# SHARED + PLUGIN_TARGET == backing target → one self-contained, dynamically
# loadable plugin (libtui_module.so), so external hosts (qml/qmlscene) can
# dlopen it from the import path.
qt_add_library(tui_module SHARED)
qt_add_qml_module(tui_module
    URI Tui
    VERSION 1.0
    PLUGIN_TARGET tui_module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Tui
    SOURCES
        src/tui/tui_item.cpp                src/tui/tui_item.h
        src/tui/tui_screen_base.cpp         src/tui/tui_screen_base.h
        src/tui/tui_screen.cpp              src/tui/tui_screen.h
        src/tui/tui_inline_region.cpp       src/tui/tui_inline_region.h
        src/tui/tui_render.cpp              src/tui/tui_render.h
        src/tui/tui_painter.cpp             src/tui/tui_painter.h
        src/tui/tui_theme.cpp               src/tui/tui_theme.h
        src/tui/tui_skin.cpp                src/tui/tui_skin.h
        src/tui/tui_glyphs.cpp              src/tui/tui_glyphs.h
        src/tui/tui_layout.cpp              src/tui/tui_layout.h
        src/tui/tui_popup.cpp               src/tui/tui_popup.h
        src/tui/tui_attached.cpp            src/tui/tui_attached.h
        src/tui/tui_repeater.cpp            src/tui/tui_repeater.h
        src/tui/input/key_parser.cpp        src/tui/input/key_parser.h
        src/tui/input/tui_keys.cpp          src/tui/input/tui_keys.h
        src/tui/terminal/raw_mode.cpp       src/tui/terminal/raw_mode.h
        src/tui/render/unicode_width.cpp    src/tui/render/unicode_width.h
        src/tui/render/cell_buffer.cpp      src/tui/render/cell_buffer.h
        src/tui/render/ansi_emitter.cpp     src/tui/render/ansi_emitter.h
        src/tui/widgets/label.cpp           src/tui/widgets/label.h
        src/tui/widgets/button.cpp          src/tui/widgets/button.h
        src/tui/widgets/input.cpp           src/tui/widgets/input.h
        src/tui/widgets/progress.cpp        src/tui/widgets/progress.h
        src/tui/widgets/list.cpp            src/tui/widgets/list.h
        src/tui/widgets/spinner.cpp         src/tui/widgets/spinner.h
        src/tui/widgets/table.cpp           src/tui/widgets/table.h
        src/tui/widgets/viewport.cpp        src/tui/widgets/viewport.h
        src/tui/widgets/scrollview.cpp      src/tui/widgets/scrollview.h
        src/tui/widgets/canvas.cpp          src/tui/widgets/canvas.h
        src/tui/widgets/checkbox.cpp        src/tui/widgets/checkbox.h
        src/tui/widgets/textedit.cpp        src/tui/widgets/textedit.h
        src/tui/widgets/radio.cpp           src/tui/widgets/radio.h
        src/tui/widgets/selectionlist.cpp   src/tui/widgets/selectionlist.h
        src/tui/widgets/tree.cpp            src/tui/widgets/tree.h
)
# `src` resolves the inter-header "tui/..." includes; the per-directory entries
# let the generated qmltyperegistrations.cpp resolve its bare-basename
# `#include <button.h>` / `<tui_layout.h>` guards (moc records only basenames).
target_include_directories(tui_module PRIVATE
    src
    src/tui
    src/tui/input
    src/tui/render
    src/tui/terminal
    src/tui/widgets
    ${YOGA_INCLUDE_DIR})
target_link_libraries(tui_module PRIVATE Qt6::Core Qt6::Qml ${YOGA_LIBRARY})
target_compile_options(tui_module PRIVATE -Wall -Wextra -Wpedantic)

# Install the loadable plugin + qmldir + .qmltypes into the QML import path.
# The .qrc is a build-time artifact; not needed at runtime.
install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/Tui/"
        DESTINATION "${QML_INSTALL_DIR}/Tui"
        PATTERN "*.qrc" EXCLUDE)

# ----------------------------------------------------------------------------
# TuiQml — the DEFAULT SKIN: pure-QML widget appearances built ON TOP of the Tui
# module. Zero C++: it ships only .qml files that `import Tui` and supply a
# widget's appearance (paint + measure via onPaintRequested, self-sizing via
# contentWidth/Height). DefaultSkin.qml is a `Tui.Skin` mapping each widget name
# to its QML appearance; the C++ types in `Tui` are the perf skin. Coverage is
# partial by design — widgets without a twin (Canvas/ScrollView/Tree/…) keep
# their built-in C++ appearance. Loadable by any QML host.
# ----------------------------------------------------------------------------
qt_add_library(tuiqml_module SHARED)
qt_add_qml_module(tuiqml_module
    URI TuiQml
    VERSION 1.0
    PLUGIN_TARGET tuiqml_module
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/TuiQml
    QML_FILES
        src/tui_qml/Label.qml
        src/tui_qml/Hbox.qml
        src/tui_qml/Vbox.qml
        src/tui_qml/Button.qml
        src/tui_qml/Checkbox.qml
        src/tui_qml/Progress.qml
        src/tui_qml/Spinner.qml
        src/tui_qml/Stack.qml
        src/tui_qml/List.qml
        src/tui_qml/Table.qml
        src/tui_qml/Input.qml
        src/tui_qml/TextEdit.qml
        src/tui_qml/RadioButton.qml
        src/tui_qml/SelectionList.qml
        src/tui_qml/Tree.qml
        src/tui_qml/DefaultSkin.qml
)
install(DIRECTORY "${CMAKE_BINARY_DIR}/qml/TuiQml/"
        DESTINATION "${QML_INSTALL_DIR}/TuiQml"
        PATTERN "*.qrc" EXCLUDE)

# ----------------------------------------------------------------------------
# qorejs — the interpreter binary. Imports the Tui plugin at runtime.
# ----------------------------------------------------------------------------
add_executable(qorejs
    src/main.cpp
    src/runner.cpp
    src/qml_runner.cpp
    src/engine_setup.cpp
    src/event_tracker.cpp
    src/promise.cpp
    src/require.cpp
    src/esm_loader.cpp
    src/worker.cpp
    src/timers.cpp
    src/exit.cpp
    src/signal_handler.cpp
    src/qt_bindings/register_all.cpp
    src/qt_bindings/register_qml_bindings.cpp
    src/qt_bindings/js_keys.h
    src/qt_bindings/js_file.cpp
    src/qt_bindings/js_file_info.cpp
    src/qt_bindings/js_io_device.cpp
    src/qt_bindings/js_process.cpp
    src/qt_bindings/js_dir.cpp
    src/qt_bindings/js_file_system_watcher.cpp
    src/qt_bindings/js_sys_info.cpp
    src/qt_bindings/js_timer.cpp
    src/qt_bindings/js_url.cpp
    src/qt_bindings/js_date_time.cpp
    src/qt_bindings/js_regular_expression.cpp
    src/qt_bindings/js_tcp_server.cpp
    src/qt_bindings/js_tcp_socket.cpp
    src/qt_bindings/js_udp_socket.cpp
    src/qt_bindings/js_network_access_manager.cpp
    src/qt_bindings/js_network_request.cpp
    src/qt_bindings/js_network_reply.cpp
    src/qt_bindings/js_network_reply_wrapper.cpp
    src/qt_bindings/js_dbus_interface.cpp
    src/qt_bindings/js_settings.cpp
    src/qt_bindings/js_standard_paths.cpp
    src/qt_bindings/js_text_stream.cpp
    src/qt_bindings/js_cryptographic_hash.cpp
    src/qt_bindings/js_temporary_file.cpp
    src/qt_bindings/js_temporary_dir.cpp
    src/qt_bindings/js_storage_info.cpp
    src/qt_bindings/js_save_file.cpp
    src/qt_bindings/js_sql_database.cpp
    src/qt_bindings/js_sql_query.cpp
)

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
add_executable(qoreml src/qoreml_main.cpp)
target_compile_definitions(qoreml PRIVATE QOREML_VERSION="${PROJECT_VERSION}")
target_link_libraries(qoreml PRIVATE Qt6::Core Qt6::Qml)
target_compile_options(qoreml PRIVATE -Wall -Wextra -Wpedantic)
install(TARGETS qoreml RUNTIME DESTINATION bin)
