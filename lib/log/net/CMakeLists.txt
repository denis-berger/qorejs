# ----------------------------------------------------------------------------
# qorelog-net (SHARED → libqorelog-net.so, alias QoreLog::Net) — the network
# log sink (NetworkBackend: line/json/syslog over TCP/UDP, connect or listen).
# Plain C++ over QoreLog::Core + Qt6::Network; the `Log.Net` QML module
# (../qml-net) registers it for QML.
# ----------------------------------------------------------------------------
file(GLOB QORELOG_NET_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/qorelog/*.h")

qt_add_library(qorelog-net SHARED ${QORELOG_NET_SOURCES})
add_library(QoreLog::Net ALIAS qorelog-net)
target_include_directories(qorelog-net PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
set_target_properties(qorelog-net PROPERTIES EXPORT_NAME Net)
target_link_libraries(qorelog-net PUBLIC QoreLog::Core Qt6::Network)
target_compile_options(qorelog-net PRIVATE -Wall -Wextra -Wpedantic)
# moc JSON for the Log.Net module's QML_FOREIGN registration.
qt_extract_metatypes(qorelog-net)

install(TARGETS qorelog-net EXPORT QoreLogTargets
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/qorelog DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
