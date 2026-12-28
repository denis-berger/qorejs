# cmake -DSOURCE=<repo> -DQT_VERSION=<x.y.z> -DEMSCRIPTEN=<dir> -DYOGA=<x.y.z> -DOUT=<pages> -P fill.cmake
#
# Writes the HTML files, whose @...@ depend on what was built:
#   VERSION         of everything in <pages>. Files are asked for with ?v=VERSION, since
#                   GitHub Pages lets a browser keep them for ten minutes: after an update
#                   it could combine an old qorejs.wasm with a new qorejs.js
#   QOREJS_COMMIT   and the versions of the kits, for the license page. At build time,
#                   since the commit changes without a new configure
#   TUI             "yes" if the engine has TUI in it. YOGA is "" if not
file(GLOB_RECURSE _files LIST_DIRECTORIES false "${OUT}/*")
list(FILTER _files EXCLUDE REGEX "/licenses/|/(index|pane|licenses)\\.html$")
file(GLOB _pages "${CMAKE_CURRENT_LIST_DIR}/*.html.in")
set(_hashes)
foreach(_file IN LISTS _files _pages)
    file(SHA256 "${_file}" _hash)
    string(APPEND _hashes "${_hash}")
endforeach()
string(SHA256 VERSION "${_hashes}")
string(SUBSTRING "${VERSION}" 0 12 VERSION)

execute_process(COMMAND git -C "${SOURCE}" rev-parse HEAD
    OUTPUT_VARIABLE QOREJS_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE _failed ERROR_QUIET)
set(QOREJS_CHANGED "")
if(_failed)
    # actions/checkout in a container without git leaves none.
    set(QOREJS_COMMIT "$ENV{GITHUB_SHA}")
    if(QOREJS_COMMIT STREQUAL "")
        message(FATAL_ERROR "${SOURCE} is not a git checkout: the license page has to name the commit")
    endif()
else()
    execute_process(COMMAND git -C "${SOURCE}" status --porcelain --untracked-files=no
        OUTPUT_VARIABLE _changes)
    if(NOT _changes STREQUAL "")
        set(QOREJS_CHANGED " with local changes")
    endif()
endif()
string(REGEX MATCH "^[0-9]+\\.[0-9]+" QT_SERIES "${QT_VERSION}")
file(READ "${EMSCRIPTEN}/emscripten-version.txt" _version)
string(REGEX MATCH "[0-9.]+" EMSCRIPTEN_VERSION "${_version}")

set(TUI "no")
set(YOGA_SOURCE "")
set(YOGA_NOTICE "")
if(NOT YOGA STREQUAL "")
    set(TUI "yes")
    set(YOGA_SOURCE "
    <li><a href=\"https://github.com/facebook/yoga/tree/v${YOGA}\">Yoga ${YOGA}</a>, with the patch for
      its build that is in <code>buildroot/package/yoga/</code> of qorejs</li>")
    set(YOGA_NOTICE "
  <p>The layout engine of the terminal interfaces: <a href=\"licenses/yoga.txt\">Yoga</a>.</p>")
endif()

foreach(_page index pane licenses)
    configure_file("${CMAKE_CURRENT_LIST_DIR}/${_page}.html.in" "${OUT}/${_page}.html" @ONLY)
endforeach()
