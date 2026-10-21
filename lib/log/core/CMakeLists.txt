# ----------------------------------------------------------------------------
# qorelog (SHARED → libqorelog.so, alias QoreLog::Core) — the logging core.
#
# MUST stay SHARED (plans/done/log-library.md §3.1): LogCore is process-global state
# (handler, ring, category registry, backend list). Two .so's each embedding it
# statically would give a process two LogCores and two chained handlers. The
# Log QML plugin, the lognet sink and any C++ app all link this one copy.
#
# Public headers: include/qorelog/*.h (`#include <qorelog/log-core.h>`).
# Qt Core ONLY — everything JS/QML (Logger, CallbackBackend, the qmlEngine
# origin resolver) lives in the Log QML module (../qml).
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
target_include_directories(qorelog PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
set_target_properties(qorelog PROPERTIES EXPORT_NAME Core)
target_link_libraries(qorelog PUBLIC Qt6::Core)
target_compile_options(qorelog PRIVATE -Wall -Wextra -Wpedantic)
# moc JSON so QML modules can describe LogBackend subclasses (Log.Net).
qt_extract_metatypes(qorelog)

# Standard lib dir, like libqore-core.so: the QML plugins under the import dir
# reach it through their $ORIGIN RUNPATH (qorelog_install_qml_plugin).
if(NOT EMSCRIPTEN)
    install(TARGETS qorelog EXPORT QoreLogTargets
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(DIRECTORY include/qorelog DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()
