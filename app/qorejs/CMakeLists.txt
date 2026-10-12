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
          serve-state-host.js remote-state-host.js remote-shared.js
          serve-web-host.js)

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
          "${CMAKE_SOURCE_DIR}/lib/modal-host.js")

# The --serve-state host's browser assets (plans/wui.md §11.1): the client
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

# WebAssembly spike additions (plans/wui-local-home.md §8.1): the WebSocket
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
        wasm/wasm-page.h)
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
        wui-module qore-qml-module log-module)
    qt_add_resources(qorejs "qorejs_wasm_assets"
        PREFIX "/qorejs"
        FILES wasm-spike.js wasm-wui.js)

    # The Wui documents embedded for the in-page host (qrc:/wui-spike/...):
    # TodoMVC (spike 2, §8.2) and the phone-local Device app (§3.A milestone
    # C) — and the page assets copied beside the emitted qorejs.js/.wasm.
    qt_add_resources(qorejs "qorejs_wasm_wui_doc"
        PREFIX "/wui-spike"
        BASE "${CMAKE_SOURCE_DIR}/examples/wui"
        FILES "${CMAKE_SOURCE_DIR}/examples/wui/todo.qml"
              "${CMAKE_SOURCE_DIR}/examples/wui/device-app.qml")
    # A stamped custom target, not a POST_BUILD step: POST_BUILD runs only
    # when qorejs relinks, so an edit to an asset alone (the page, sw.js)
    # left stale copies behind. This re-runs on any asset change AND on a
    # relink (qorejs is an executable target in DEPENDS ⇒ file-level dep).
    set(_wasm_page_assets
        "${CMAKE_CURRENT_SOURCE_DIR}/wui-wasm.html"
        "${CMAKE_SOURCE_DIR}/lib/web/wui.js"
        "${CMAKE_SOURCE_DIR}/examples/wui/web/todo.css")
    set(_wasm_web_only
        "${CMAKE_CURRENT_SOURCE_DIR}/wasm/index.html"
        "${CMAKE_CURRENT_SOURCE_DIR}/wasm/sw.js")
    set(_wasm_web_stamp "${CMAKE_CURRENT_BINARY_DIR}/wasm-web.stamp")
    add_custom_command(OUTPUT "${_wasm_web_stamp}"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${_wasm_page_assets} "${CMAKE_BINARY_DIR}/"
        # web/: exactly the page payload, for a device to serve
        # (`--serve-state ... --web-root build-wasm/web`, wui-local-home §6)
        # without exposing the build tree. index.html opens ?app=remote.
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/web"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${_wasm_web_only} ${_wasm_page_assets}
            "$<TARGET_FILE_DIR:qorejs>/qorejs.js"
            "$<TARGET_FILE_DIR:qorejs>/qorejs.wasm"
            "$<TARGET_FILE_DIR:qorejs>/qtloader.js"
            "${CMAKE_BINARY_DIR}/web/"
        COMMAND ${CMAKE_COMMAND} -E touch "${_wasm_web_stamp}"
        DEPENDS qorejs ${_wasm_page_assets} ${_wasm_web_only}
        VERBATIM)
    add_custom_target(qorejs-wasm-web ALL DEPENDS "${_wasm_web_stamp}")
endif()

if(NOT EMSCRIPTEN)
    install(TARGETS qorejs RUNTIME DESTINATION bin)
endif()
