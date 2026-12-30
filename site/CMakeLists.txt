# ----------------------------------------------------------------------------
# The demo page (plans/034-wui-github-pages.md): build-wasm/pages/, a folder of static
# files. The engine comes from build-wasm/web/ (app/qorejs/CMakeLists.txt), the
# examples from examples/wui/. Wasm build only.
# ----------------------------------------------------------------------------
set(_site "${CMAKE_BINARY_DIR}/pages")

file(GLOB _pages CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.css" "${CMAKE_CURRENT_SOURCE_DIR}/*.txt")
list(FILTER _pages EXCLUDE REGEX "/CMakeLists\\.txt$")
list(APPEND _pages "${CMAKE_SOURCE_DIR}/lib/web/wui.js"
    "${CMAKE_BINARY_DIR}/web/qorejs.js" "${CMAKE_BINARY_DIR}/web/qtloader.js"
    "${CMAKE_BINARY_DIR}/web/qorejs.wasm")
file(GLOB _examples CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/examples/wui/*.qml" "${CMAKE_SOURCE_DIR}/examples/wui/*.js" "${CMAKE_SOURCE_DIR}/examples/wui/web/*")
# Examples of several files, each in a folder of its own.
set(_make_folders)
set(_copy_folders)
set(_folder_files)
set(_folders poll settings thermostat tickets)
if(QOREJS_TUI)
    list(APPEND _folders terminal)
endif()
foreach(_folder IN LISTS _folders)
    file(GLOB _files CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/examples/wui/${_folder}/*.qml" "${CMAKE_SOURCE_DIR}/examples/wui/${_folder}/web/*")
    if(_folder STREQUAL "tickets")          # its tickets.qml has SQL, so the page has another
        list(FILTER _files EXCLUDE REGEX "/tickets\\.qml$")
        list(APPEND _files "${CMAKE_CURRENT_SOURCE_DIR}/tickets.qml")
    endif()
    list(APPEND _make_folders "${_site}/ex/${_folder}")
    list(APPEND _copy_folders COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_files} "${_site}/ex/${_folder}/")
    list(APPEND _folder_files ${_files})
endforeach()
# Pages made for this one, <name>.qml, around what is there for a terminal: "<name> <file>[=<new name>]...".
if(QOREJS_TUI)
    foreach(_page
            "gallery examples/tui/tui-gallery.qml=Gallery.qml"
            "cli examples/wui/admin-tree.js examples/wui/AdminDevice.qml"
            "repl")
        separate_arguments(_files UNIX_COMMAND "${_page}")
        list(POP_FRONT _files _name)
        list(APPEND _make_folders "${_site}/ex/${_name}")
        foreach(_file "site/${_name}.qml=app.qml" ${_files})
            string(REGEX MATCH "^([^=]*/)?([^=/]*)(=(.*))?$" _ "${_file}")
            set(_from "${CMAKE_SOURCE_DIR}/${CMAKE_MATCH_1}${CMAKE_MATCH_2}")
            set(_to "${CMAKE_MATCH_2}")
            if(CMAKE_MATCH_4)
                set(_to "${CMAKE_MATCH_4}")
            endif()
            list(APPEND _copy_folders COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_from}" "${_site}/ex/${_name}/${_to}")
            list(APPEND _folder_files "${_from}")
        endforeach()
    endforeach()
endif()
# Where --serve-web has /_qore/mod/Wui/.
file(GLOB _module CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/lib/wui/web/*")
file(GLOB _cliweb CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/lib/cli-web/web/*")
file(GLOB _templates CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.html.in")

# The notices of what is in qorejs.wasm: "<name>=<file>".
set(_sbom "${QT6_INSTALL_PREFIX}/sbom")
set(_notices "qorejs.txt=${CMAKE_SOURCE_DIR}/LICENSE"
    "emscripten.txt=${EMSCRIPTEN_ROOT_PATH}/LICENSE"
    "musl.txt=${EMSCRIPTEN_ROOT_PATH}/system/lib/libc/musl/COPYRIGHT"
    "llvm.txt=${EMSCRIPTEN_ROOT_PATH}/system/lib/libcxx/LICENSE.TXT")
foreach(_module_name qtbase qtdeclarative qtwebsockets)
    list(APPEND _notices "${_module_name}.spdx.txt=${_sbom}/${_module_name}-${Qt6_VERSION}.spdx")
endforeach()
if(QOREJS_TUI)
    list(APPEND _notices "yoga.txt=${QOREJS_WASM_YOGA}/LICENSE")
    file(STRINGS "${QOREJS_WASM_YOGA}/VERSION" _yoga)
else()
    set(_yoga "")
endif()
set(_copy_notices)
set(_notice_files)
foreach(_notice IN LISTS _notices)
    string(REGEX MATCH "^([^=]*)=(.*)$" _ "${_notice}")
    list(APPEND _copy_notices COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_MATCH_2}" "${_site}/licenses/${CMAKE_MATCH_1}")
    list(APPEND _notice_files "${CMAKE_MATCH_2}")
endforeach()

set(_stamp "${CMAKE_CURRENT_BINARY_DIR}/site.stamp")
add_custom_command(OUTPUT "${_stamp}"
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_make_folders} "${_site}/mod/Wui" "${_site}/mod/CliWeb" "${_site}/licenses"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_pages} "${_site}/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_examples} "${_site}/ex/"
    ${_copy_folders}
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_module} "${_site}/mod/Wui/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_cliweb} "${_site}/mod/CliWeb/"
    ${_copy_notices}
    COMMAND ${CMAKE_COMMAND} "-DSOURCE=${CMAKE_SOURCE_DIR}" "-DQT_VERSION=${Qt6_VERSION}"
        "-DEMSCRIPTEN=${EMSCRIPTEN_ROOT_PATH}" "-DYOGA=${_yoga}" "-DOUT=${_site}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/fill.cmake"
    COMMAND ${CMAKE_COMMAND} -E touch "${_stamp}"
    DEPENDS ${_pages} ${_examples} ${_folder_files} ${_module} ${_cliweb} ${_notice_files}
        ${_templates} "${CMAKE_CURRENT_SOURCE_DIR}/fill.cmake"
    VERBATIM)
add_custom_target(qorejs-wasm-site ALL DEPENDS "${_stamp}")
add_dependencies(qorejs-wasm-site qorejs-wasm-web)
