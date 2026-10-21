# ----------------------------------------------------------------------------
# qore-lognet — the qorejs `require('qore:lognet')` door onto QoreLog::Net's
# NetworkBackend (lib/log/net). A plain dlopen'd .so holding only the
# qorejs_register_module entrypoint; the QML door is the `Log.Net` module
# (lib/log/qml-net), not this.
#
# Deliberately NOT a QML module: it ships no qmldir, so `import Qore.LogNet`
# fails as "not installed" instead of resolving to an empty module. The
# require loader finds it as Qore/LogNet/libqore-lognet.so (the no-qmldir
# fallback in lib/qore-runtime/native-bindings.cpp). Links neither qore-core
# (a log sink is passive — no EventTracker lifecycle) nor Log's QML plugin.
# ----------------------------------------------------------------------------
add_library(qore-lognet SHARED lognet-entrypoint.cpp)
target_link_libraries(qore-lognet PRIVATE QoreLog::Net Qt6::Core Qt6::Qml)
target_compile_options(qore-lognet PRIVATE -Wall -Wextra -Wpedantic)
set_target_properties(qore-lognet PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Qore/LogNet)

# Same $ORIGIN RUNPATH scheme as the log QML plugins (qorelog_install_qml_plugin).
set(_dest "${QML_INSTALL_DIR}/Qore/LogNet")
file(RELATIVE_PATH _rel "/${_dest}" "/${CMAKE_INSTALL_LIBDIR}")
set_target_properties(qore-lognet PROPERTIES
    INSTALL_RPATH "$ORIGIN/${_rel};${CMAKE_INSTALL_RPATH}")
install(TARGETS qore-lognet LIBRARY DESTINATION "${_dest}")
