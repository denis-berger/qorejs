#pragma once

// The modes of the wasm build (plans/027-wui-local-home.md §8). The desktop has none of this.

#ifdef Q_OS_WASM

class QString;

// What `require('qore:<name>')` finds without dlopen: 'httpserver' -> { WebSocket }. To be called
// before the runtime is set up.
void registerWasmBuiltinModules();

// The address of the device: ?ws=host:port of the page, default 127.0.0.1:4242.
QString wasmDeviceUrl();

// What the page wants: its `window.__qoreApp`, else the URL's ?app= query, else "".
// "wui" runs the documents the page hands over (runWasmWui), "remote" the
// phone-local home (runWasmRemoteState); anything else boots spike 1 (runWasmSpike).
QString wasmAppParam();

// Documents from the page (plans/034-wui-github-pages.md): wasm-wui.js, with the global
// `WuiChannels`. All of these return as the modes in remote-mode.h do.
int runWasmWui(class QQmlEngine& engine, class EventTracker& tracker);

// The app document for ?app=remote, a resource: ?doc=, default qrc:/wui-spike/device-app.qml.
QString wasmDocParam();

// The home on a phone (§3.A): remote-state-host.js, with a channel to the page for the Wui document
// and argv[1] = device, argv[2] = app document.
int runWasmRemoteState(class QQmlEngine& engine, class EventTracker& tracker);

// wasm-spike.js: engine and link, nothing on the page.
int runWasmSpike(class QQmlEngine& engine, class EventTracker& tracker);

#endif // Q_OS_WASM
