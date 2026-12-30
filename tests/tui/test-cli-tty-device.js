#!/usr/bin/env qorejs
// requires: network
// cli.runTui() with opts.ttyDevice: the prompt is on that device, one for each call, each
// with its own tree.
var { QTcpServer, QTcpSocket } = require('qore:network');
var cli = require('../../lib/cli');
var kept = [], failed = 0;

function check(what, ok, got) {
    if (ok) return;
    failed++;
    console.error("FAIL: " + what + ", got " + JSON.stringify(got));
}
function frame(type, text) { return String.fromCharCode(type) + "\x00\x00\x00" + String.fromCharCode(text.length) + text; }

// A peer that types `lines` and hands over what it saw.
function run(name, lines) {
    return new Promise(function (resolve) {
        var server = new QTcpServer(), peer = new QTcpSocket(), got = "";
        kept.push(server, peer);
        server.listen("127.0.0.1", 0);
        peer.readyRead.connect(function () { got += String(peer.readAll()); });
        server.newConnection.connect(function () {
            var tree = cli.tree({ system: cli.singleton({ schema: { name: "string" }, backend: cli.array([{ name: name }]) }) });
            kept.push(cli.runTui(tree, { ttyDevice: server.nextPendingConnection() }));
            peer.write(frame(3, JSON.stringify({ cols: 60, rows: 10, tier: "truecolor" })));
            lines.forEach(function (line) { peer.write(frame(1, line + "\r")); });
        });
        peer.connectToHost("127.0.0.1", server.serverPort());
        (function look() {
            if (got.indexOf("/system> print") < 0 || got.indexOf(name) < 0) return setTimeout(look, 20);
            resolve(got);
        })();
    });
}

Promise.all([run("alpha", ["/system", "print"]), run("beta", ["/system", "print"])]).then(function (seen) {
    check("the first one has its own tree", seen[0].indexOf("beta") < 0, seen[0]);
    check("and the second", seen[1].indexOf("alpha") < 0, seen[1]);
    print(failed ? "" : "OK");
    exit(failed ? 1 : 0);
}).catch(function (e) { console.error("FAIL: " + e); exit(1); });
setTimeout(function () { console.error("FAIL: too slow"); exit(1); }, 8000);
