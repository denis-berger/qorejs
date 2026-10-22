add_executable(qorelog-qml-app main.cpp)
qt_add_resources(qorelog-qml-app ui FILES main.qml)
target_link_libraries(qorelog-qml-app PRIVATE QoreLog::Core Qt6::Core Qt6::Qml)
target_compile_definitions(qorelog-qml-app PRIVATE
    QORELOG_QML_DIR="${QoreLog_QML_DIR}")
