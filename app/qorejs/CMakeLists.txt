# ----------------------------------------------------------------------------
# qorejs — the interpreter binary. main.cpp drives the run modes; the engine
# wiring lives in the reusable qore-runtime lib (installRuntimeOn/makeRuntime),
# which transitively pulls in qore-core + qt-bindings. Imports the Tui plugin
# at runtime.
# ----------------------------------------------------------------------------
file(GLOB QOREJS_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h")

# Under Emscripten, qt_add_executable emits the .html/.wasm/qtloader.js set;
# on desktop the plain executable is all we want (no Gui, no app shell).
if(EMSCRIPTEN)
    qt_add_executable(qorejs ${QOREJS_SOURCES})
else()
    add_executable(qorejs ${QOREJS_SOURCES})
endif()

# Embed the Tui REPL document so `qorejs -i` on an interactive TTY can load it
# from qrc:/qorejs/repl-tui.qml (no install-path lookup). `import Tui` still
# resolves via the engine's runtime import paths regardless of the qrc URL.
qt_add_resources(qorejs "qorejs_assets"
    PREFIX "/qorejs"
    FILES repl-tui.qml serve-host.js remote-client.qml
          serve-state-host.js state-publisher.js remote-state-host.js remote-shared.js
          serve-web-host.js web-screen.qml mdns-endpoint.js discover-host.js ble-seam.js)

# Shared halves that live in lib/ (the rung-5 state seam's device-proxy.js —
# also require'd from source by tests/test-device-codegen.js, so it must stay
# there — and lib/modal-host.js, the fullscreen-modal machinery repl-tui.qml
# and lib/cli-tui.qml both import). Embed them BY PATH rather than copying: one
# source of truth, and BASE aliases them onto the same /qorejs prefix, so a
# qrc-loaded device-proxy.js sees __dirname == ":/qorejs" and finds
# device-remote.qml beside itself with no change. This is also what makes an
# INSTALLED qorejs self-sufficient — nothing installs lib/*.js today.
qt_add_resources(qorejs "qorejs_state_assets"
    PREFIX "/qorejs"
    BASE "${CMAKE_SOURCE_DIR}/lib"
    FILES "${CMAKE_SOURCE_DIR}/lib/device-proxy.js"
          "${CMAKE_SOURCE_DIR}/lib/device-local.qml"
          "${CMAKE_SOURCE_DIR}/lib/device-remote.qml"
          "${CMAKE_SOURCE_DIR}/lib/modal-host.js"
          "${CMAKE_SOURCE_DIR}/lib/ble-frames.js"
          "${CMAKE_SOURCE_DIR}/lib/qr.js")

# The --serve-state host's browser assets (plans/020-wui.md §11.1): the client
# library and the auto-generated page, served at /_qore/ and /_auto/ straight
# out of qrc (:/qorejs/web/...). Globbed so a new asset needs no edit here.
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

# WebAssembly spike additions (plans/027-wui-local-home.md §8.1): the WebSocket
# CLIENT wrapper compiled straight into the binary — no dlopen, and
# js-http-server.* stays out (no Qt6::HttpServer on wasm; the server half is
# desktop-only anyway). wasm-mode.cpp serves it to JS as the builtin
# 'qore:httpserver' namespace, so remote-state-host.js's
# `require('qore:httpserver')` works unmodified.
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
    # IDBFS (persistent cache dir) + the FS/ENV runtime methods the page's
    # preRun uses to mount it and to set QOREJS_* knobs (?env.NAME=value).
    target_link_options(qorejs PRIVATE -lidbfs.js -sFORCE_FILESYSTEM=1)
    # ONE comma string, set (not APPENDed): a CMake list would be split into
    # bogus em++ inputs. Extend the string to export more.
    set_property(TARGET qorejs PROPERTY QT_WASM_EXTRA_EXPORTED_METHODS "FS,ENV,addRunDependency,removeRunDependency")
    target_include_directories(qorejs PRIVATE
        "${CMAKE_SOURCE_DIR}/lib/qt-bindings/httpserver"
        "${CMAKE_CURRENT_SOURCE_DIR}/wasm")
    # wui-module is the STATIC Wui QML module (lib/wui under EMSCRIPTEN); the
    # link pulls its plugin init object, so `import Wui` resolves in-binary.
    # The STATIC Qore/Log modules back the Sys/Fs/Crypto/Bytes/Mime/Log
    # globals (aliasQoreSingletons/aliasLogSingleton) the remote-state host
    # needs.
    target_link_libraries(qorejs PRIVATE Qt6::Network Qt6::WebSockets
        wui-module cliweb-module qore-qml-module log-module)
    if(QOREJS_TUI)
        target_link_libraries(qorejs PRIVATE tui-module tuiqml-module)
    endif()
    qt_add_resources(qorejs "qorejs_wasm_assets"
        PREFIX "/qorejs"
        FILES wasm-spike.js wasm-wui.js)
    # For documents of the demo page: a document in :/qore-memory/<n>/ finds it as the examples
    # do in the source tree, at ../../lib/cli.js.
    qt_add_resources(qorejs "qorejs_wasm_lib"
        PREFIX "/lib"
        BASE "${CMAKE_SOURCE_DIR}/lib"
        FILES "${CMAKE_SOURCE_DIR}/lib/cli.js")

    # The Wui document embedded for the phone-local home (qrc:/wui-spike/..., §3.A
    # milestone C), and the page assets copied beside the emitted qorejs.js/.wasm.
    # The documents of wasm-wui.js come from its page (site/).
    qt_add_resources(qorejs "qorejs_wasm_wui_doc"
        PREFIX "/wui-spike"
        BASE "${CMAKE_SOURCE_DIR}/examples/wui"
        FILES "${CMAKE_SOURCE_DIR}/examples/wui/device-app.qml")
    # web/: exactly the page payload, for a device to serve
    # (`--serve-state ... --web-root build-wasm/web`, wui-local-home §6)
    # without exposing the build tree. index.html opens ?app=remote.
    #
    # Custom commands, not a POST_BUILD step: POST_BUILD runs only when qorejs
    # relinks, so an edit to an asset alone (the page, sw.js) left stale
    # copies behind. Two steps, so a page edit does not redo the wasm one:
    #   - qorejs.wasm (on a relink): the build tree keeps the debug build;
    #     web/ gets it optimized for size and without DWARF/`name` (35 MB ->
    #     ~8.4 MB) by the emsdk's own wasm-opt. QOREJS_WASM_WEB_OPTIMIZE=OFF
    #     copies it as built (to debug the device-served page).
    #   - the page assets (on any change, or a relink).
    # Both write a gzip -9 sibling (<file>.gz) beside the larger files, which
    # serveStatic sends as Content-Encoding: gzip (wasm ~8.4 -> ~2.7 MB on the
    # wire). A deploy may drop the plain copies: a gz-only file still serves.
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
        # Feature flags by hand: the linked module carries no target_features
        # section to detect them from.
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
