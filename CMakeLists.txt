cmake_minimum_required(VERSION 3.21)
project(dosjs LANGUAGES CXX VERSION 0.6.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Qml Network DBus Sql)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBGPIOD REQUIRED libgpiod)

# Yoga (flexbox layout engine) — static lib from libyoga-dev
find_path(YOGA_INCLUDE_DIR NAMES yoga/Yoga.h)
find_library(YOGA_LIBRARY NAMES yogacore)

add_executable(dosjs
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
    src/qt_bindings/register_all.cpp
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
    src/qt_bindings/js_gpio_chip.cpp
    src/qt_bindings/js_gpio_line.cpp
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
    src/signal_handler.cpp
    src/tui/tui_item.cpp
    src/tui/tui_screen_base.cpp
    src/tui/tui_screen.cpp
    src/tui/tui_inline_region.cpp
    src/tui/input/key_parser.cpp
    src/tui/input/tui_keys.cpp
    src/tui/tui_render.cpp
    src/tui/register_tui.cpp
    src/tui/terminal/raw_mode.cpp
    src/tui/render/unicode_width.cpp
    src/tui/render/cell_buffer.cpp
    src/tui/render/ansi_emitter.cpp
    src/tui/widgets/label.cpp
    src/tui/widgets/button.cpp
    src/tui/widgets/input.cpp
    src/tui/widgets/progress.cpp
    src/tui/widgets/list.cpp
    src/tui/widgets/spinner.cpp
    src/tui/widgets/table.cpp
    src/tui/widgets/scrollview.cpp
    src/tui/widgets/canvas.cpp
    src/tui/widgets/checkbox.cpp
    src/tui/widgets/textedit.cpp
    src/tui/tui_layout.cpp
    src/tui/tui_attached.cpp
    src/tui/tui_repeater.cpp
)

target_include_directories(dosjs PRIVATE src ${LIBGPIOD_INCLUDE_DIRS} ${YOGA_INCLUDE_DIR})
target_link_libraries(dosjs PRIVATE Qt6::Core Qt6::Qml Qt6::Network Qt6::DBus Qt6::Sql
                                    ${LIBGPIOD_LIBRARIES} gpiodcxx ${YOGA_LIBRARY})

target_compile_options(dosjs PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS dosjs RUNTIME DESTINATION bin)
