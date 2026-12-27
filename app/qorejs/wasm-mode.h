#pragma once

// WebAssembly spike host (plans/027-wui-local-home.md §8.1). The whole file is
// Q_OS_WASM-only: on desktop there is no wasm mode and no builtin module
// table entry — the binary never registers one.

#ifdef Q_OS_WASM

class QString;

// Register the statically linked modules served by `require('qore:<name>')`
// under wasm (no dlopen there). Called once from main() before the runtime is
// wired. Currently one entry: 'httpserver' -> { WebSocket } (the client
// wrapper only; see wasm-mode.cpp).
void registerWasmBuiltinModules();

// The state-seam device address, from the page URL's ?ws=host:port query
// (default 127.0.0.1:4242). One artifact, any desktop peer.
QString wasmDeviceUrl();

// What the page wants: its `window.__qoreApp`, else the URL's ?app= query, else "".
// "wui" runs the documents the page hands over (runWasmWui), "remote" the
// phone-local home (runWasmRemoteState); anything else boots spike 1 (runWasmSpike).
QString wasmAppParam();

// Wui documents from the page (plans/034-wui-github-pages.md): the global `WuiChannels`
// makes a channel per pane, and :/qorejs/wasm-wui.js loads a document onto each.
// Same runner convention as runWasmSpike.
int runWasmWui(class QQmlEngine& engine, class EventTracker& tracker);

// The page URL's ?doc= query: the embedded app document for ?app=remote
// (default qrc:/wui-spike/device-app.qml).
QString wasmDocParam();

// Milestone C (§3.A): the phone-local home. Installs the in-page channel and
// runs the REAL remote-state host (argv[1] = device, argv[2] = app document),
// which generates the Device proxies from the device's interface and loads
// the Wui app onto the channel. Same runner convention.
int runWasmRemoteState(class QQmlEngine& engine, class EventTracker& tracker);

// Boot :/qorejs/wasm-spike.js on the wired engine. Runner convention: >= 0
// exit now with that code, -1 enter the event loop.
int runWasmSpike(class QQmlEngine& engine, class EventTracker& tracker);

#endif // Q_OS_WASM
