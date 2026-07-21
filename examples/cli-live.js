#!/usr/bin/env qorejs
// examples/cli-live.js — hierarchical CLI over LIVE kernel state (cli.live).
//
// The fourth backend: cli.live(readFn, {schema, key, update}) wraps a function
// that returns FRESH OS state on every read. `print` re-runs it each call, so a
// value that changes underneath you is reflected with no rebuild — the case
// array (static), sql (table), and qobject (one object) don't cover. Here two
// /proc files drive two singletons; /proc/uptime is read twice ~100 ms apart so
// you can SEE it tick up. The opaque id is a natural key (opts.key); the backend
// is read-only by default (add/remove/set fail; pass opts.update to enable set,
// e.g. a writable /sys knob). Pure JS: no // requires: directive.
//
// Usage: qorejs examples/cli-live.js

var cli = require("../lib/cli");

// Read a /proc file as UTF-8 text. quirk #14: never gate /proc reads on atEnd()
// — open, readAll, close.
function readProc(path) {
    var f = new QFile(path);
    if (!f.open(QIODevice.ReadOnly)) return "";
    var text = f.readAll().toString();   // QByteArray -> ArrayBuffer -> UTF-8
    f.close();
    return text;
}

var tree = cli.tree({
    system: {
        // /proc/uptime: "12345.67 9876.54" -> seconds since boot.
        uptime: cli.singleton({
            schema: { seconds: "float" },
            backend: cli.live(function () {
                var s = readProc("/proc/uptime").trim().split(/\s+/);
                return [{ seconds: parseFloat(s[0]) || 0 }];
            })
        }),
        // /proc/meminfo: MemTotal / MemFree (kB -> MiB).
        mem: cli.singleton({
            schema: { memTotal: "int", memFree: "int" },
            backend: cli.live(function () {
                var text = readProc("/proc/meminfo");
                function mi(k) { var m = text.match(new RegExp(k + ":\\s*(\\d+)")); return m ? Math.round(parseInt(m[1], 10) / 1024) : 0; }
                return [{ memTotal: mi("MemTotal"), memFree: mi("MemFree") }];
            })
        })
    }
});

function run(line) {
    console.log(tree.prompt() + line);
    var out = tree.dispatch(line);
    if (out) console.log(out);
}

console.log("qorejs cli over live /proc state");
console.log("---");

run("/system/uptime print");
run("/system/mem print");

// Re-read uptime after a beat — cli.live re-runs readFn every print, so the
// value ticks up (~0.1 s here). That's the live trait, made visible.
setTimeout(function () {
    console.log("(100 ms later — readFn re-ran on the second print)");
    run("/system/uptime print");
    // export of a live read-only backend is a point-in-time snapshot: the lines
    // are emitted, but a read-only backend (no opts.update) rejects `set` on
    // replay — schema-field readOnly and backend writability are separate axes.
    run("/system export");
    exit(0);
}, 100);
