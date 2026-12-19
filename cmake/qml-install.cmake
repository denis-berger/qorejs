# qore_install_qml_module(<target> <reldir> [FLAT])
#
# Install a QML module built into ${CMAKE_BINARY_DIR}/qml/<reldir>. The plugin
# .so goes through install(TARGETS), not a copy of the build tree: only that
# replaces the build-tree RUNPATH with an $ORIGIN-relative one and lets
# `--strip` / CPack strip it. lib/log has its own twin
# (qorelog_install_qml_plugin), as it also builds standalone.
#
# FLAT: install only qmldir + .qmltypes, for a module whose build dir also
# holds other modules (Qore, the parent of every Qore.<Name>).
function(qore_install_qml_module target reldir)
    cmake_parse_arguments(PARSE_ARGV 2 ARG "FLAT" "" "")
    set(dest "${QML_INSTALL_DIR}/${reldir}")
    set(builddir "${CMAKE_BINARY_DIR}/qml/${reldir}")

    if(IS_ABSOLUTE "${QML_INSTALL_DIR}")
        set(rpath ${CMAKE_INSTALL_RPATH})
    else()
        file(RELATIVE_PATH rel "/${dest}" "/${CMAKE_INSTALL_LIBDIR}")
        set(rpath "$ORIGIN/${rel}" ${CMAKE_INSTALL_RPATH})
    endif()
    set_target_properties(${target} PROPERTIES INSTALL_RPATH "${rpath}")
    install(TARGETS ${target} LIBRARY DESTINATION "${dest}")

    if(ARG_FLAT)
        install(FILES "${builddir}/qmldir" "${builddir}/${target}.qmltypes"
                DESTINATION "${dest}")
    else()
        install(DIRECTORY "${builddir}/"
                DESTINATION "${dest}"
                PATTERN "*.qrc" EXCLUDE
                PATTERN "*.so" EXCLUDE)
    endif()
endfunction()
