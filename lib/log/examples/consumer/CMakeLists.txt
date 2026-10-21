# A minimal non-qorejs consumer of an INSTALLED QoreLog — the package-config
# check (lib/log/tests/check-standalone.sh). Not part of any in-tree build:
#   cmake -S lib/log/examples/consumer -B b -DCMAKE_PREFIX_PATH=<prefix>
cmake_minimum_required(VERSION 3.21)
project(qorelog-consumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.5 REQUIRED COMPONENTS Core)
find_package(QoreLog REQUIRED)

add_executable(qorelog-consumer main.cpp)
target_link_libraries(qorelog-consumer PRIVATE QoreLog::Core Qt6::Core)
