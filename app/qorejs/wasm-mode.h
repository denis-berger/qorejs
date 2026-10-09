#pragma once

// WebAssembly spike host (plans/wui-local-home.md §8.1). The whole file is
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

// The page URL's ?app= query ("" when absent). "wui" selects the in-page
// TodoMVC host (runWasmWui); anything else boots spike 1 (runWasmSpike).
QString wasmAppParam();

// Spike 2 (§8.2): expose the in-page channel as the global `WuiChannel` and
// boot :/qorejs/wasm-wui.js, which loads the embedded Wui document onto it.
// Same runner convention as runWasmSpike.
int runWasmWui(class QQmlEngine& engine, class EventTracker& tracker);

// Boot :/qorejs/wasm-spike.js on the wired engine. Runner convention: >= 0
// exit now with that code, -1 enter the event loop.
int runWasmSpike(class QQmlEngine& engine, class EventTracker& tracker);

#endif // Q_OS_WASM
