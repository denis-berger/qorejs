add_executable(qorelog-network main.cpp)
target_link_libraries(qorelog-network PRIVATE QoreLog::Net Qt6::Core Qt6::Network)
