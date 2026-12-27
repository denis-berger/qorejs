# cmake -DSOURCE=<repo> -DQT_VERSION=<x.y.z> -DEMSCRIPTEN=<dir> -DOUT=<licenses.html> -P licenses.cmake
#
# Fills in what qorejs.wasm was built from. At build time, since the commit changes
# without a new configure.
execute_process(COMMAND git -C "${SOURCE}" rev-parse HEAD
    OUTPUT_VARIABLE QOREJS_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE RESULT_VARIABLE _failed ERROR_QUIET)
if(_failed)
    message(FATAL_ERROR "${SOURCE} is not a git checkout: the license page has to name the commit")
endif()
execute_process(COMMAND git -C "${SOURCE}" status --porcelain --untracked-files=no
    OUTPUT_VARIABLE _changes)
set(QOREJS_CHANGED "")
if(NOT _changes STREQUAL "")
    set(QOREJS_CHANGED " with local changes")
endif()
string(REGEX MATCH "^[0-9]+\\.[0-9]+" QT_SERIES "${QT_VERSION}")
file(READ "${EMSCRIPTEN}/emscripten-version.txt" _version)
string(REGEX MATCH "[0-9.]+" EMSCRIPTEN_VERSION "${_version}")
configure_file("${CMAKE_CURRENT_LIST_DIR}/licenses.html.in" "${OUT}" @ONLY)
