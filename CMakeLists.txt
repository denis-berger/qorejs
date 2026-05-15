cmake_minimum_required(VERSION 3.21)
project(dosjs LANGUAGES CXX VERSION 0.1.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Qml Network)

add_executable(dosjs
    src/main.cpp
    src/runner.cpp
    src/qml_runner.cpp
    src/engine_setup.cpp
    src/event_tracker.cpp
    src/promise.cpp
    src/require.cpp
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
    src/qt_bindings/js_tcp_socket.cpp
    src/qt_bindings/js_udp_socket.cpp
    src/qt_bindings/js_network_access_manager.cpp
    src/qt_bindings/js_network_request.cpp
    src/qt_bindings/js_network_reply.cpp
    src/qt_bindings/js_network_reply_wrapper.cpp
    src/signal_handler.cpp
)

target_include_directories(dosjs PRIVATE src)
target_link_libraries(dosjs PRIVATE Qt6::Core Qt6::Qml Qt6::Network)

target_compile_options(dosjs PRIVATE -Wall -Wextra -Wpedantic)

install(TARGETS dosjs RUNTIME DESTINATION bin)
