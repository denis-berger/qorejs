#!/usr/bin/env qorejs
// requires: httpserver
// Test-only server for the rung-5 reject-on-disconnect regression. Accepts the
// /device WebSocket, sends just enough interface for the client to codegen a
// proxy, reads the client's first frame (a method `call`), then closes WITHOUT
// replying — so the client's call() promise stays pending until the link drops,
// which is exactly what Remote._failPending must reject.
//   qorejs tests/tui/fixtures/rung5-hang-server.js [host:port]
var { HttpServer } = require('qore:httpserver');

// The minimum a client needs to build a proxy with a callable toggleLed().
var IFACE = {
    typeName: "HangDevice",
    properties: [{ name: "cpuTemperature", type: "double", writable: true,
                   constant: false, notify: "cpuTemperatureChanged" }],
    signals: [],
    methods: [{ name: "toggleLed", returnType: "QVariant", signature: "toggleLed()", args: [] }],
    enums: []
};

var bind = argv[1] || "127.0.0.1:0";
var colon = bind.lastIndexOf(":");
var host = (colon >= 0) ? bind.slice(0, colon) : "0.0.0.0";
var port = parseInt((colon >= 0) ? bind.slice(colon + 1) : bind, 10);
if (isNaN(port) || port < 0 || port > 65535) { print("invalid host:port '" + bind + "'"); exit(1); }

var server = new HttpServer();
server.ws('/device', function (ws) {
    var hung = false;
    ws.send(JSON.stringify({ t: "iface", id: 0, name: "SystemInfo",
                             hash: "hang", iface: IFACE }));
    // The first inbound frame is the client's call. Receive it (so the promise
    // is definitively in flight), then drop the link — no `ret` is ever sent.
    ws.message.connect(function () {
        if (hung) return;
        hung = true;
        ws.close(4001, "hang");
    });
});

var bound = server.listen(host, port);
if (!bound || bound < 0) { print("listen failed on " + host + ":" + port); exit(1); }
print("hang-server on " + host + ":" + bound);
