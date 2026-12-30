#!/usr/bin/env qorejs
// requires: network
// Screen.ttyProtocol is "auto" by default: a device that names its protocol itself, as that of Wui's
// Terminal does, is not taken for telnet when nothing comes from it for a second. One that names
// none is.
var { QTcpServer, QTcpSocket } = require('qore:network');
var kept = [], failed = 0, left = 0;

function check(what, ok, got) {
    if (ok) return;
    failed++;
    console.error("FAIL: " + what + ", got " + JSON.stringify(got));
}
function run(what, own, done) {
    left++;
    var server = new QTcpServer(), got = "";
    var device = Qt.createQmlObject("import Qore.Network\nTcpSocket { " + own + " }", server);
    kept.push(server, device);
    server.newConnection.connect(function () {
        var peer = server.nextPendingConnection();
        kept.push(peer);
        peer.readyRead.connect(function () { got += new Uint8Array(peer.readAll()).join() + ","; });
        var comp = Qt.createComponent("file://" + __dirname + "/fixtures/WuiTerminalScreen.qml");
        if (comp.status === 3) { console.error(comp.errorString()); return exit(1); }
        var screen = comp.createObject(null, { ttyDevice: device });
        kept.push(screen);
        check(what + ": the default", screen.ttyProtocol === "auto", screen.ttyProtocol);
        setTimeout(function () {
            done(got);
            if (--left === 0) { print(failed ? "" : "OK"); exit(failed ? 1 : 0); }
        }, 1500);
    });
    server.listen("127.0.0.1", 0);
    device.connectToHost("127.0.0.1", server.serverPort());
}
run("stream", "property string ttyProtocol: 'stream'", function (got) {
    check("stream: nothing before the handshake", got === "", got);
});
run("unknown", "", function (got) {
    check("unknown: the negotiation of telnet (IAC)", /^255,/.test(got), got);
});
setTimeout(function () { console.error("FAIL: too slow"); exit(1); }, 8000);
