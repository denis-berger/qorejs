#!/usr/bin/env qorejs
// A CLI for values that change by themselves: cli.live(read, {schema, key, update}) calls read() for
// each `print`. Here from two files in /proc. Read-only without `update`.
//
//   qorejs examples/cli-live.js

var cli = require("../lib/cli");

// Not until atEnd(), which is true from the start in /proc.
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

// Read again: the uptime has moved.
setTimeout(function () {
    console.log("(100 ms later — readFn re-ran on the second print)");
    run("/system/uptime print");
    // Gives `set` lines, which a read-only node would refuse.
    run("/system export");
    exit(0);
}, 100);
