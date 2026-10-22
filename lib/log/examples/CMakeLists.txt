# QoreLog examples — each a small app against an INSTALLED QoreLog, built and
# run by lib/log/tests/check-standalone.sh. Not part of any in-tree build:
#   cmake -S lib/log/examples -B b -DCMAKE_PREFIX_PATH=<prefix>
# Every example exits 0 iff it saw what it demonstrates, so the check script can
# just run them.
cmake_minimum_required(VERSION 3.21)
project(qorelog-examples LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Qml Network)
find_package(QoreLog REQUIRED COMPONENTS Net)
qt_standard_project_setup()

add_subdirectory(consumer)        # Core only: qC* + FileBackend with a filter
add_subdirectory(custom-backend)  # subclass LogBackend
add_subdirectory(network)         # NetworkBackend from C++
add_subdirectory(qml-app)         # C++ QQmlEngine + `import Log`, one shared ring
