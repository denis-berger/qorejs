#!/usr/bin/env qorejs
// requires: network lognet
// The end of a process with a NetworkBackend whose collector has no address: the socket logs
// a warning when it goes, and the logger was gone by then (review finding R12-3).
// A process waits for a lookup that is under way, with a slow name server longer than this
// test does: one try of a second for each server.
Sys.setenv("RES_OPTIONS", "timeout:1 attempts:1");
var CHILD = "var { NetworkBackend } = require('qore:lognet'); var nb = new NetworkBackend(); " +
    "nb.host = 'no-such-host.invalid'; nb.port = 5140; nb.setFilter('*', 'off'); nb.setFilter('app', 'dbg'); Log.addBackend(nb); " +
    "Log.get('app').wrn('hello'); setTimeout(() => exit(7), ";
var left = 6, failed = 0;
[0, 0, 50, 50, 300, 300].forEach(function (ms) {
    var p = new QProcess();
    p.finished.connect(function (code) {
        if (code !== 7) { ++failed; console.error("FAIL: exit code " + code + " after " + ms + " ms"); }
        if (--left === 0) { if (!failed) print("OK"); exit(failed ? 1 : 0); }
    });
    p.start(new QFileInfo("/proc/self/exe").canonicalFilePath(), ["-e", CHILD + ms + ")"]);
});
setTimeout(function () { console.error("FAIL: timeout"); exit(1); }, 15000);
