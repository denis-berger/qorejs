// The first wasm host (plans/027-wui-local-home.md §8.1): connects to a `--serve-state` device and
// logs every frame. argv[1]: host:port or a ws:// URL, from ?ws= of the page.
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
