add_executable(qorelog-custom-backend main.cpp)
target_link_libraries(qorelog-custom-backend PRIVATE QoreLog::Core Qt6::Core)
