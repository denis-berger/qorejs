#!/usr/bin/env qorejs
// requires: httpserver
// A hostile "device" for test-rung5-evil.sh: speaks the state seam and puts
// code, a path or an inherited name where the client expects plain data.
//   qorejs fixtures/rung5-evil-server.js <variant>
var { HttpServer } = require('qore:httpserver');
var which = argv[1];

function iface() {
    return { t: "iface", id: 0, name: "Dev", hash: "h",
             iface: { typeName: "x", signals: [], methods: [], enums: [],
                      properties: [{ name: "temp", type: "int", writable: true, notify: "tempChanged" }] } };
}
// Runs if it is evaluated as QML/JS on the client.
var CODE = '(function () { var f = new QFile(Sys.getenv("EVIL_MARK")); ' +
           'f.open(QIODevice.WriteOnly); f.write("x"); f.close(); return 0; })()';
var f = iface();
if (which === "id")            f.id = CODE;
else if (which === "name")     f.name = "../../escaped";
else if (which === "relay")    f.name = "Remote";
else if (which === "comment")
    f.iface.typeName = "x\u2028QtObject { property var p: " + CODE + " }\u2028";
else if (which === "shape")    f.iface.properties = [null];
else if (which === "type")     f.iface.properties[0].type = "constructor";
else if (which !== "proto" && which !== "good") { print("unknown variant " + which); exit(1); }

var server = new HttpServer();
(function () { return this; })().__evil = server;
server.ws("/device", function (ws) {
    ws.send(JSON.stringify(f));
    // The id is a lookup key on the client: an inherited one must not reach
    // Object.prototype.
    if (which === "proto")
        ws.send('{"t":"dump","id":"__proto__","props":{"polluted":"yes"}}');
    ws.send('{"t":"dump","id":0,"props":{"temp":5}}');
});
print("serving evil on 127.0.0.1:" + server.listen("127.0.0.1", 0));
