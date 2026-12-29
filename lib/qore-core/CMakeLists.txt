# libqore-core.so: the ONE part of qorejs that a dlopen'd Qore.* plugin may link. SHARED, because the
# plugins and the program have to use the same state. It needs Qt only, so a plugin loads in any host.
# What only a host needs is in qore-runtime.
file(GLOB QORE_CORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

# WebAssembly: no shared libraries.
if(EMSCRIPTEN)
    qt_add_library(qore-core STATIC ${QORE_CORE_SOURCES})
else()
    qt_add_library(qore-core SHARED ${QORE_CORE_SOURCES})
endif()
target_include_directories(qore-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qore-core PUBLIC Qt6::Core Qt6::Qml)
target_compile_options(qore-core PRIVATE -Wall -Wextra -Wpedantic)

# In the library directory: the program and the plugins find it there by their RPATH.
if(NOT EMSCRIPTEN)
    install(TARGETS qore-core
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
