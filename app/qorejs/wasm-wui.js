// qorejs WASM spike 2 (plans/027-wui-local-home.md §8.2) — qrc:/qorejs/wasm-wui.js.
// Renders a Wui document in THIS page: WuiSync runs in the wasm engine, the
// patcher (wui.js) in the page, and frames cross the in-page bridge — the
// C++ WuiChannel global (app/qorejs/wasm/wui-in-page-channel.*), never a
// socket. Served by app/qorejs/wui-wasm.html. No async/await (quirk #2).

// `channel` MUST be an initial property: the Page starts syncing once it is
// complete (same contract as serve-web-host.js's Session load).
var comp = Qt.createComponent("qrc:/wui-spike/todo.qml");
var page = comp.createObject(null, { channel: WuiChannel });
if (!page)
    console.error("wasm-wui: " + comp.errorString());
