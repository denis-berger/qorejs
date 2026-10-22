# Against an installed QoreLog: cmake -S lib/log/examples -B b -DCMAKE_PREFIX_PATH=<prefix>
# Each example exits 0 iff it worked (tests/check-standalone.sh runs them).
cmake_minimum_required(VERSION 3.21)
project(qorelog-examples LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Qml Network)
find_package(QoreLog REQUIRED COMPONENTS Net)
qt_standard_project_setup()

add_subdirectory(consumer)
add_subdirectory(custom-backend)
add_subdirectory(network)
add_subdirectory(qml-app)
