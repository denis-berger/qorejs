#!/usr/bin/env qorejs
// requires: network lognet
// NetworkBackend with mode "listen": each client has a filter of its own. Another line replaces it, and
// one that is no JSON is ignored. c1 sends such a line, then asks for "net", later for "sys"; c2
// sends nothing and gets all.
var { QTcpServer, QTcpSocket } = require('qore:network');
var { NetworkBackend } = require('qore:lognet');

function fail(msg) { console.error("FAIL:", msg); exit(1); }

var reserve = new QTcpServer();
if (!reserve.listen("127.0.0.1", 0)) fail("reserve listen");
var port = reserve.serverPort();
reserve.close();

var nb = new NetworkBackend();
nb.mode = "listen";
nb.host = "127.0.0.1";
nb.port = port;
nb.format = "json";
Log.addBackend(nb);
nb.start();

var c1 = new QTcpSocket(), c2 = new QTcpSocket();
var r1 = "", r2 = "";
c1.readyRead.connect(function () { r1 += String(c1.readAll()); });
c2.readyRead.connect(function () { r2 += String(c2.readAll()); });

function msgsOf(s) {
    return s.split("\n").filter(function (x) { return x.length > 0; })
            .map(function (x) { return JSON.parse(x).msg; });
}

var connected = 0;
function bothConnected() {
    if (++connected < 2) return;

    // c1: malformed line (must be ignored), then a valid whitelist of "net".
    c1.write("this is not json\n");
    c1.write('{"default":"off","filters":{"net":"dbg"}}\n');
    // c2: no control line → pass-through.

    setTimeout(batch1, 250);
}

function batch1() {
    Log.get("net").inf("A_net");
    Log.get("sys").err("B_sys");

    setTimeout(function () {
        var m1 = msgsOf(r1), m2 = msgsOf(r2);
        if (m1.join(",") !== "A_net")
            fail("c1 (filtered to net) should have only A_net, got: " + m1.join(","));
        if (m2.join(",") !== "A_net,B_sys")
            fail("c2 (pass-through) should have both, got: " + m2.join(","));

        // REPLACE c1's filter: now only "sys".
        r1 = ""; r2 = "";
        c1.write('{"default":"off","filters":{"sys":"dbg"}}\n');
        setTimeout(batch2, 250);
    }, 500);
}

function batch2() {
    Log.get("net").inf("C_net");
    Log.get("sys").wrn("D_sys");

    setTimeout(function () {
        var m1 = msgsOf(r1), m2 = msgsOf(r2);
        if (m1.join(",") !== "D_sys")
            fail("c1 after REPLACE (to sys) should have only D_sys, got: " + m1.join(","));
        if (m2.join(",") !== "C_net,D_sys")
            fail("c2 still pass-through should have both, got: " + m2.join(","));
        console.log("LOGNET_MULTICLIENT_OK");
        exit(0);
    }, 500);
}

c1.connected.connect(bothConnected);
c2.connected.connect(bothConnected);
c1.connectToHost("127.0.0.1", port);
c2.connectToHost("127.0.0.1", port);

setTimeout(function () { fail("timeout"); }, 6000);
