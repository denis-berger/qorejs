# ----------------------------------------------------------------------------
# The demo page (plans/034-wui-github-pages.md): build-wasm/pages/, a folder of static
# files. The engine comes from build-wasm/web/ (app/qorejs/CMakeLists.txt), the
# examples from examples/wui/. Wasm build only.
# ----------------------------------------------------------------------------
set(_site "${CMAKE_BINARY_DIR}/pages")

file(GLOB _pages CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.html" "${CMAKE_CURRENT_SOURCE_DIR}/*.js"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.css" "${CMAKE_CURRENT_SOURCE_DIR}/*.txt")
list(FILTER _pages EXCLUDE REGEX "/CMakeLists\\.txt$")
list(APPEND _pages "${CMAKE_SOURCE_DIR}/lib/web/wui.js"
    "${CMAKE_BINARY_DIR}/web/qorejs.js" "${CMAKE_BINARY_DIR}/web/qtloader.js"
    "${CMAKE_BINARY_DIR}/web/qorejs.wasm")
file(GLOB _examples CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/examples/wui/*.qml" "${CMAKE_SOURCE_DIR}/examples/wui/web/*")
# Where --serve-web has /_qore/mod/Wui/.
file(GLOB _module CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/lib/wui/web/*")

# The notices of what is in qorejs.wasm: "<name>=<file>".
set(_sbom "${QT6_INSTALL_PREFIX}/sbom")
set(_notices "qorejs.txt=${CMAKE_SOURCE_DIR}/LICENSE"
    "emscripten.txt=${EMSCRIPTEN_ROOT_PATH}/LICENSE"
    "musl.txt=${EMSCRIPTEN_ROOT_PATH}/system/lib/libc/musl/COPYRIGHT"
    "llvm.txt=${EMSCRIPTEN_ROOT_PATH}/system/lib/libcxx/LICENSE.TXT")
foreach(_module_name qtbase qtdeclarative qtwebsockets)
    list(APPEND _notices "${_module_name}.spdx.txt=${_sbom}/${_module_name}-${Qt6_VERSION}.spdx")
endforeach()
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
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_site}/ex" "${_site}/mod/Wui" "${_site}/licenses"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_pages} "${_site}/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_examples} "${_site}/ex/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_module} "${_site}/mod/Wui/"
    ${_copy_notices}
    COMMAND ${CMAKE_COMMAND} "-DSOURCE=${CMAKE_SOURCE_DIR}" "-DQT_VERSION=${Qt6_VERSION}"
        "-DEMSCRIPTEN=${EMSCRIPTEN_ROOT_PATH}" "-DOUT=${_site}/licenses.html"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/licenses.cmake"
    COMMAND ${CMAKE_COMMAND} -E touch "${_stamp}"
    DEPENDS ${_pages} ${_examples} ${_module} ${_notice_files}
        "${CMAKE_CURRENT_SOURCE_DIR}/licenses.html.in" "${CMAKE_CURRENT_SOURCE_DIR}/licenses.cmake"
    VERBATIM)
add_custom_target(qorejs-wasm-site ALL DEPENDS "${_stamp}")
add_dependencies(qorejs-wasm-site qorejs-wasm-web)
