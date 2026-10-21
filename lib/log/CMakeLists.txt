# ----------------------------------------------------------------------------
# log — structured logging (per-category filtering + a dispatch handler behind
# Qt's message-handler slot), split for reuse outside qorejs
# (plans/log-library.md):
#
#   core/  libqorelog.so (QoreLog::Core) — LogCore, backends, filter. The
#          process-global dispatch state lives HERE, one copy per process.
#   qml/   the host-portable `Log` QML module (`import Log`) — the `Log`
#          singleton over the core. Any QML host (`qml`, qoreml, qorejs) can
#          load it. NOT linked into the qorejs binary; qorejs aliases the
#          singleton to a bare `Log` JS global via a throwaway `import Log`
#          component (one backing object, two seams).
#   net/   libqorelog-net.so (QoreLog::Net) — NetworkBackend (Qt6::Network).
#   qml-net/  the `Log.Net` QML module (`import Log.Net`) registering it.
#
# ZERO qore-core dependency.
# ----------------------------------------------------------------------------
# Install a QML plugin target + its module dir (qmldir, .qmltypes) under
# ${QML_INSTALL_DIR}/<reldir>, with an $ORIGIN-relative RUNPATH to the lib dir
# so the plugin finds libqorelog.so at any install prefix.
function(qorelog_install_qml_plugin target builddir reldir)
    set(dest "${QML_INSTALL_DIR}/${reldir}")
    file(RELATIVE_PATH rel "/${dest}" "/${CMAKE_INSTALL_LIBDIR}")
    set_target_properties(${target} PROPERTIES INSTALL_RPATH "$ORIGIN/${rel};${CMAKE_INSTALL_RPATH}")
    install(TARGETS ${target} LIBRARY DESTINATION "${dest}")
    install(DIRECTORY "${builddir}/"
            DESTINATION "${dest}"
            PATTERN "*.qrc" EXCLUDE
            PATTERN "*.so" EXCLUDE)
endfunction()

option(QORELOG_BUILD_NET "Build the network log sink (QoreLog::Net + Log.Net; Qt6::Network)" ON)
if(EMSCRIPTEN)
    set(QORELOG_BUILD_NET OFF)
endif()

add_subdirectory(core)
add_subdirectory(qml)
if(QORELOG_BUILD_NET)
    add_subdirectory(net)
    add_subdirectory(qml-net)
endif()
