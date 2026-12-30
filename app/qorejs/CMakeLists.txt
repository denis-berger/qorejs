# The qorejs binary: the run modes, on top of qore-runtime.
file(GLOB QOREJS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

# Under Emscripten this also makes the .html and qtloader.js.
if(EMSCRIPTEN)
    qt_add_executable(qorejs ${QOREJS_SOURCES})
else()
    add_executable(qorejs ${QOREJS_SOURCES})
endif()

# Embedded, so that an installed binary has them.
qt_add_resources(qorejs "qorejs_assets"
    PREFIX "/qorejs"
    FILES repl-tui.qml serve-host.js remote-client.qml
          serve-state-host.js state-publisher.js remote-state-host.js remote-shared.js
          serve-web-host.js web-screen.qml mdns-endpoint.js discover-host.js ble-seam.js)

# Files of lib/ that others use from there too, so they stay. BASE puts them under the same prefix:
# device-proxy.js finds device-remote.qml beside itself in both places.
qt_add_resources(qorejs "qorejs_state_assets"
    PREFIX "/qorejs"
    BASE "${CMAKE_SOURCE_DIR}/lib"
    FILES "${CMAKE_SOURCE_DIR}/lib/device-proxy.js"
          "${CMAKE_SOURCE_DIR}/lib/device-local.qml"
          "${CMAKE_SOURCE_DIR}/lib/device-remote.qml"
          "${CMAKE_SOURCE_DIR}/lib/modal-host.js"
          "${CMAKE_SOURCE_DIR}/lib/prompt-line.js"
          "${CMAKE_SOURCE_DIR}/lib/ble-frames.js"
          "${CMAKE_SOURCE_DIR}/lib/qr.js")

# What browsers get from the hosts: :/qorejs/web/...
file(GLOB_RECURSE QOREJS_WEB_ASSETS CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/lib/web/*")
qt_add_resources(qorejs "qorejs_web_assets"
    PREFIX "/qorejs"
    BASE "${CMAKE_SOURCE_DIR}/lib"
    FILES ${QOREJS_WEB_ASSETS})

# Emit to the build root (build/qorejs) — tests, examples and docs reference it.
set_target_properties(qorejs PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
target_link_libraries(qorejs PRIVATE qore-runtime)
target_compile_definitions(qorejs PRIVATE QOREJS_VERSION="${PROJECT_VERSION}")
target_compile_options(qorejs PRIVATE -Wall -Wextra -Wpedantic)

# The WebSocket client is built in and served as 'qore:httpserver' by wasm-mode.cpp: there is no
# dlopen. The server is left out, a browser tab cannot listen.
if(EMSCRIPTEN)
    target_sources(qorejs PRIVATE
        "${CMAKE_SOURCE_DIR}/lib/qt-bindings/httpserver/js-web-socket.cpp"
        "${CMAKE_SOURCE_DIR}/lib/qt-bindings/httpserver/web-socket-device.cpp"
        wasm/wui-in-page-channel.cpp
        wasm/wui-in-page-channel.h
        wasm/wasm-fs.cpp
        wasm/wasm-fs.h
        wasm/wasm-page.cpp
        wasm/wasm-page.h
        wasm/in-page-socket.cpp
        wasm/in-page-socket.h)
    # IDBFS: a folder that lasts. The page mounts it and sets QOREJS_* through FS and ENV.
    target_link_options(qorejs PRIVATE -lidbfs.js -sFORCE_FILESYSTEM=1)
    # ONE string with commas: em++ would take the items of a CMake list for input files.
    set_property(TARGET qorejs PROPERTY QT_WASM_EXTRA_EXPORTED_METHODS "FS,ENV,addRunDependency,removeRunDependency")
    target_include_directories(qorejs PRIVATE
        "${CMAKE_SOURCE_DIR}/lib/qt-bindings/httpserver"
        "${CMAKE_CURRENT_SOURCE_DIR}/wasm")
    # Static QML modules. Behind the globals Sys, Fs, Crypto, Bytes, Mime and Log are Qore and Log.
    target_link_libraries(qorejs PRIVATE Qt6::Network Qt6::WebSockets
        wui-module cliweb-module qore-qml-module log-module)
    if(QOREJS_TUI)
        target_link_libraries(qorejs PRIVATE tui-module tuiqml-module)
    endif()
    qt_add_resources(qorejs "qorejs_wasm_assets"
        PREFIX "/qorejs"
        FILES wasm-spike.js wasm-wui.js)
    # For documents of the demo page: a document in :/qore-memory/<n>/ finds it as the examples
    # do in the source tree, at ../../lib/cli.js. The others are those it uses in a terminal.
    qt_add_resources(qorejs "qorejs_wasm_lib"
        PREFIX "/lib"
        BASE "${CMAKE_SOURCE_DIR}/lib"
        FILES "${CMAKE_SOURCE_DIR}/lib/cli.js"
              "${CMAKE_SOURCE_DIR}/lib/cli-tui.qml"
              "${CMAKE_SOURCE_DIR}/lib/cli-width.qml"
              "${CMAKE_SOURCE_DIR}/lib/modal-host.js"
              "${CMAKE_SOURCE_DIR}/lib/prompt-line.js")

    # The document of the home on a phone. Those of wasm-wui.js come from its page (site/).
    qt_add_resources(qorejs "qorejs_wasm_wui_doc"
        PREFIX "/wui-spike"
        BASE "${CMAKE_SOURCE_DIR}/examples/wui"
        FILES "${CMAKE_SOURCE_DIR}/examples/wui/device-app.qml")
    # web/: what a device serves to browsers (`--serve-state ... --web-root build-wasm/web`),
    # without the rest of the build tree.
    #
    # Custom commands, since POST_BUILD runs only when qorejs is linked again, not when the page has
    # changed. Two, so that a change of the page does not optimize qorejs.wasm once more. In web/
    # that file is without debug info (35 -> 8.4 MB), the one in the build tree keeps it.
    #
    # serveStatic() sends the .gz beside the larger files (wasm: 2.7 MB), also without the plain one.
    option(QOREJS_WASM_WEB_OPTIMIZE "wasm-opt -Oz + strip debug info for build-wasm/web/qorejs.wasm" ON)
    get_filename_component(_em_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    find_program(QOREJS_WASM_OPT wasm-opt HINTS "${_em_dir}/../bin")
    find_program(QOREJS_GZIP gzip)
    set(_web "${CMAKE_BINARY_DIR}/web")
    set(_gzip_wasm)
    set(_gzip_assets)
    if(QOREJS_GZIP)
        set(_gzip_wasm COMMAND "${QOREJS_GZIP}" -9 -n -k -f "${_web}/qorejs.wasm")
        set(_gzip_assets COMMAND "${QOREJS_GZIP}" -9 -n -k -f
            "${_web}/qorejs.js" "${_web}/qtloader.js" "${_web}/wui.js" "${_web}/ble-frames.js"
            "${_web}/wui-wasm.html")
    else()
        message(WARNING "gzip not found: build-wasm/web/ gets no precompressed .gz siblings")
    endif()

    set(_web_wasm "${_web}/qorejs.wasm")
    if(QOREJS_WASM_WEB_OPTIMIZE AND QOREJS_WASM_OPT)
        # Named by hand: the linked module does not say which features it uses.
        set(_wasm_step COMMAND "${QOREJS_WASM_OPT}" -Oz
            --enable-bulk-memory --enable-mutable-globals --enable-sign-ext
            --enable-nontrapping-float-to-int --strip-debug --strip-producers
            "$<TARGET_FILE_DIR:qorejs>/qorejs.wasm" -o "${_web_wasm}")
    else()
        if(QOREJS_WASM_WEB_OPTIMIZE)
            message(WARNING "wasm-opt not found beside ${CMAKE_CXX_COMPILER}: build-wasm/web/qorejs.wasm keeps its debug info (~35 MB)")
        endif()
        set(_wasm_step COMMAND ${CMAKE_COMMAND} -E copy
            "$<TARGET_FILE_DIR:qorejs>/qorejs.wasm" "${_web_wasm}")
    endif()
    add_custom_command(OUTPUT "${_web_wasm}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_web}"
        ${_wasm_step}
        ${_gzip_wasm}
        DEPENDS qorejs
        VERBATIM)

    set(_wasm_page_assets
        "${CMAKE_CURRENT_SOURCE_DIR}/wui-wasm.html"
        "${CMAKE_SOURCE_DIR}/lib/web/wui.js"
        "${CMAKE_SOURCE_DIR}/lib/ble-frames.js")
    set(_wasm_web_only
        "${CMAKE_CURRENT_SOURCE_DIR}/wasm/index.html"
        "${CMAKE_CURRENT_SOURCE_DIR}/wasm/sw.js")
    set(_wasm_web_stamp "${CMAKE_CURRENT_BINARY_DIR}/wasm-web.stamp")
    add_custom_command(OUTPUT "${_wasm_web_stamp}"
        BYPRODUCTS "${_web}/qorejs.js" "${_web}/qtloader.js"    # site/ needs them, and Ninja to know
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${_wasm_page_assets} "${CMAKE_BINARY_DIR}/"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${_web}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${_wasm_web_only} ${_wasm_page_assets}
            "$<TARGET_FILE_DIR:qorejs>/qorejs.js"
            "$<TARGET_FILE_DIR:qorejs>/qtloader.js"
            "${_web}/"
        ${_gzip_assets}
        COMMAND ${CMAKE_COMMAND} -E touch "${_wasm_web_stamp}"
        DEPENDS qorejs ${_wasm_page_assets} ${_wasm_web_only}
        VERBATIM)
    add_custom_target(qorejs-wasm-web ALL DEPENDS "${_wasm_web_stamp}" "${_web_wasm}")
endif()

if(NOT EMSCRIPTEN)
    install(TARGETS qorejs RUNTIME DESTINATION bin)
endif()
