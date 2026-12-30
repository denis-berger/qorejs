# require('qore:lognet'), the door for scripts to QoreLog::Net's NetworkBackend; the one for QML is
# `import Log.Net` (lib/log/qml-net).
#
# No QML module: without a qmldir `import Qore.LogNet` fails as "not installed" instead of finding an
# empty module, and the loader falls back to Qore/LogNet/libqore-lognet.so. It does not need
# qore-core, a log sink keeps no process.
add_library(qore-lognet SHARED lognet-entrypoint.cpp)
target_link_libraries(qore-lognet PRIVATE QoreLog::Net Qt6::Core Qt6::Qml)
target_compile_options(qore-lognet PRIVATE -Wall -Wextra -Wpedantic)
set_target_properties(qore-lognet PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Qore/LogNet)

# The RUNPATH as in qorelog_install_qml_plugin.
set(_dest "${QML_INSTALL_DIR}/Qore/LogNet")
file(RELATIVE_PATH _rel "/${_dest}" "/${CMAKE_INSTALL_LIBDIR}")
set_target_properties(qore-lognet PROPERTIES
    INSTALL_RPATH "$ORIGIN/${_rel};${CMAKE_INSTALL_RPATH}")
install(TARGETS qore-lognet LIBRARY DESTINATION "${_dest}")
