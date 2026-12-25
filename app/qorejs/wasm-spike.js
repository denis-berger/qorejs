// qorejs WASM spike (plans/027-wui-local-home.md §8.1) — qrc:/qorejs/wasm-spike.js.
// Boots the state-seam WebSocket client in the browser against a desktop
// `qorejs --serve-state` and logs every protocol frame to the console. Proves
// engine + seam, no renderer.
//
// argv[1] (set by wasm-mode.cpp from the page's ?ws= or the default):
// "host:port" or a full ws:// URL. No async/await (V4 quirk #2).
var { WebSocket } = require('qore:httpserver'); // builtin table under wasm

var target = argv[1] || "127.0.0.1:4242";
var m = /^(wss?):\/\/(.*)$/.exec(target);
var url = (m ? m[1] : "ws") + "://" + (m ? m[2] : target) + "/device";

console.log("wasm-spike: qorejs engine up in the browser, dialing " + url);
var ws = new WebSocket();
ws.connected.connect(function () {
    console.log("wasm-spike: connected (QWebSocket -> browser WebSocket)");
});
ws.message.connect(function (text) {
    console.log("wasm-spike ▶ " + text); // iface / dump / prop / sig / log frames
});
ws.closed.connect(function (code, reason) {
    console.log("wasm-spike: closed " + code + (reason ? ": " + reason : ""));
});
ws.error.connect(function (err) {
    console.log("wasm-spike: error: " + err);
});
ws.open(url);
