#!/usr/bin/env bash
# requires: serial
# QSerialPort without the event loop, and its settings. waitForReadyRead() always said false,
# at once. (plans/030-global-review.md, R14-1)
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
command -v socat >/dev/null || { echo "SKIP: no socat"; exit 0; }
tmp=$(mktemp -d)
timeout 30 socat "pty,raw,echo=0,link=$tmp/a" "pty,raw,echo=0,link=$tmp/b" & socat=$!
trap 'kill $socat 2>/dev/null; rm -rf "$tmp"' EXIT
for _ in $(seq 100); do [ -e "$tmp/a" ] && [ -e "$tmp/b" ] && break; sleep 0.05; done

cat >"$tmp/sync.js" <<'JS'
var P = require("qore:serial").QSerialPort, t = require(argv[1] + "/../lib/test.js");
var a = new P(argv[2] + "/a"), b = new P(argv[2] + "/b");
t.run("settings before and after open", function () {
    [["BaudRate", 9600, 115200], ["DataBits", P.Data7, P.Data8], ["Parity", P.EvenParity, P.NoParity],
     ["StopBits", P.TwoStop, P.OneStop], ["FlowControl", P.HardwareControl, P.NoFlowControl]].forEach(function (s) {
        var get = s[0][0].toLowerCase() + s[0].slice(1);
        t.ok(a["set" + s[0]](s[1]), s[0]);
        t.equal(a[get](), s[1]);
        t.ok(a["set" + s[0]](s[2]), s[0]);
    });
    t.ok(a.open(P.ReadWrite) && b.open(P.ReadWrite), a.errorString() + b.errorString());
    t.ok(a.setBaudRate(P.Baud9600));
    t.equal(a.baudRate(), 9600);
});
t.run("nothing to read", function () {
    var start = Date.now();
    t.equal(b.waitForReadyRead(200), false);
    t.ok(Date.now() - start >= 150, "it waited: " + (Date.now() - start));
    t.equal(b.error(), P.TimeoutError);
    b.clearError();
    t.equal(b.error(), P.NoError);
});
t.run("lines", function () {
    t.equal(a.write("one\ntwo"), 7);
    t.equal(a.bytesToWrite(), 7);
    t.ok(a.waitForBytesWritten(1000));
    t.equal(a.bytesToWrite(), 0);
    while (b.bytesAvailable() < 7) t.ok(b.waitForReadyRead(1000), b.errorString());
    t.ok(b.canReadLine() && !b.atEnd());
    t.equal(b.readLine().toString(), "one\n");
    t.ok(!b.canReadLine());
    t.equal(b.read(2).toString() + "," + b.readAll().toString(), "tw,o");
    t.ok(b.atEnd());
});
t.run("cleared", function () {
    a.write("lost"); a.flush();
    t.ok(b.waitForReadyRead(1000) && b.clear());
    t.equal(b.bytesAvailable(), 0);
});
a.close(); b.close();
t.summary();
JS
timeout 20 "$BIN" "$tmp/sync.js" "$PWD" "$tmp"
