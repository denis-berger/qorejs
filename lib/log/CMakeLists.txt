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

add_subdirectory(core)
add_subdirectory(qml)
