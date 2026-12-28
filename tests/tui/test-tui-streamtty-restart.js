#!/usr/bin/env qorejs
// requires: network
// A second handshake is from a peer that has nothing any more (a page that was reloaded): the
// screen enters its own screen again, asks for the mouse and draws everything, also when size
// and colors are the same. Both with the protocol given and found out.
var { QTcpServer, QTcpSocket } = require('qore:network');
var kept = [], failed = 0, left = 0;

function check(what, ok, got) {
    if (ok) return;
    failed++;
    console.error("FAIL: " + what + ", got " + JSON.stringify(got));
}
function run(protocol) {
    left++;
    var server = new QTcpServer(), peer = new QTcpSocket(), got = "";
    kept.push(server, peer);
    server.listen("127.0.0.1", 0);
    peer.readyRead.connect(function () { got += String(peer.readAll()); });
    function hello() {
        var size = JSON.stringify({ cols: 40, rows: 5, tier: "truecolor" });
        peer.write("\x03\x00\x00\x00" + String.fromCharCode(size.length) + size);
    }
    server.newConnection.connect(function () {
        var comp = Qt.createComponent("file://" + __dirname + "/fixtures/WuiTerminalScreen.qml");
        if (comp.status === 3) { console.error(comp.errorString()); return exit(1); }
        kept.push(comp.createObject(null, { ttyDevice: server.nextPendingConnection(), ttyProtocol: protocol }));
        hello();
        setTimeout(function () {
            var first = got;
            got = "";
            check(protocol + ": the first one", /^\x1b\[\?1049h\x1b\[\?25l[^]*\x1b\[\?1002h[^]*clicked 0/.test(first), first);
            hello();
            setTimeout(function () {
                check(protocol + ": the second one", got === first, got);
                if (--left === 0) { print(failed ? "" : "OK"); exit(failed ? 1 : 0); }
            }, 200);
        }, 200);
    });
    peer.connectToHost("127.0.0.1", server.serverPort());
}
run("stream");
run("auto");
setTimeout(function () { console.error("FAIL: too slow"); exit(1); }, 8000);
