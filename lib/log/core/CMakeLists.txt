# libqorelog.so. Must stay SHARED: two static copies = two LogCores, two
# chained handlers. Qt Core only; anything JS/QML belongs in ../qml.
file(GLOB QORELOG_CORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/qorelog/*.h")

# wasm: no dlopen; linked into the one executable.
if(EMSCRIPTEN)
    qt_add_library(qorelog STATIC ${QORELOG_CORE_SOURCES})
else()
    qt_add_library(qorelog SHARED ${QORELOG_CORE_SOURCES})
endif()
add_library(QoreLog::Core ALIAS qorelog)
target_include_directories(qorelog PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
set_target_properties(qorelog PROPERTIES EXPORT_NAME Core)
target_link_libraries(qorelog PUBLIC Qt6::Core)
target_compile_options(qorelog PRIVATE -Wall -Wextra -Wpedantic)
# moc JSON so QML modules can describe LogBackend subclasses (Log.Net).
qt_extract_metatypes(qorelog)

if(NOT EMSCRIPTEN)
    install(TARGETS qorelog EXPORT QoreLogTargets
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(DIRECTORY include/qorelog DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()
