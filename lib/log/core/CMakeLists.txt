# ----------------------------------------------------------------------------
# qorelog (SHARED → libqorelog.so, alias QoreLog::Core) — the logging core.
#
# MUST stay SHARED (plans/log-library.md §3.1): LogCore is process-global state
# (handler, ring, category registry, backend list). Two .so's each embedding it
# statically would give a process two LogCores and two chained handlers. The
# Log QML plugin, the lognet sink and any C++ app all link this one copy.
#
# Public headers: include/qorelog/*.h (`#include <qorelog/log-core.h>`).
# Logger / CallbackBackend are still here (they need Qt6::Qml) until the core
# is de-JS'd (§4.1); their headers are private to lib/log.
# ----------------------------------------------------------------------------
file(GLOB QORELOG_CORE_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/qorelog/*.h")

# STATIC under EMSCRIPTEN, linked into the qorejs executable (no dlopen in a
# browser tab) — one copy by construction there.
if(EMSCRIPTEN)
    qt_add_library(qorelog STATIC ${QORELOG_CORE_SOURCES})
else()
    qt_add_library(qorelog SHARED ${QORELOG_CORE_SOURCES})
endif()
add_library(QoreLog::Core ALIAS qorelog)
target_include_directories(qorelog PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(qorelog PUBLIC Qt6::Core Qt6::Qml)
target_compile_options(qorelog PRIVATE -Wall -Wextra -Wpedantic)

# Standard lib dir, like libqore-core.so: the QML plugins under the import dir
# resolve it through the global CMAKE_INSTALL_RPATH.
if(NOT EMSCRIPTEN)
    install(TARGETS qorelog
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
