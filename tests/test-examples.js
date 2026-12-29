#!/usr/bin/env qorejs
// Run each example as a subprocess and verify exit code + output.
// Dog-fooding: uses qorejs's own QProcess + signalToPromise to test qorejs.
var t = require("../lib/test");

var BIN = "/proc/self/exe", LOG = "/tmp/qorejs-logrun-" + Sys.pid + ".log";

var PLUGINS = new QFileInfo(BIN).canonicalFilePath().replace(/[^\/]*$/, "qml/Qore/");

var examples = [
    { file: "examples/hello.js",
      stdoutHas: ["hello, qorejs"] },
    { file: "examples/hello.qml",
      stdoutHas: ["hello, qorejs (QML mode)"] },
    { file: "examples/log.js",
      stdoutHas: ["bringing up network layer", "connected to postgres://localhost"] },
    { file: "lib/log/examples/qml/log.qml",
      stdoutHas: ["started from QML", "debug detail from QML"] },
    { file: "examples/sysinfo.js",
      stdoutHas: ["host:", "kernel:", "arch:"] },
    { file: "examples/sysenv.js",
      stdoutHas: ["pid:", "run id:", "token:", "payload:"] },
    { file: "examples/sysinfo.qml",
      stdoutHas: ["host:", "kernel:", "tmp exists:"] },
    { file: "examples/cpuinfo.js",
      stdoutHas: ["CPUs:", "[0] "] },
    { file: "examples/argv.js", args: ["one", "two"],
      stdoutHas: ["script:", "__filename:", "args:"] },
    { file: "examples/ls.js", args: ["/tmp"],
      stdoutHas: ["/tmp/"] },
    { file: "examples/du.js", args: [__dirname],
      stdoutHas: ["\t" + __dirname] },
    { file: "examples/find.js", args: [__dirname, "test-examples*.js"],
      stdoutHas: [__filename, "2 files"] },
    { file: "examples/pipe.js",
      stdoutHas: ["HELLO FROM QOREJS"] },
    { file: "examples/url-parse.js", args: ["https://example.com/path?q=1"],
      stdoutHas: ["scheme:", "host:", "path:"] },
    { file: "examples/timestamp.js",
      stdoutHas: ["ISO:", "epoch:", "+7d:"] },
    { file: "examples/grep.js", args: ["processor", "/proc/cpuinfo"],   // "model" is x86 only
      stdoutHas: ["match"] },
    { file: "examples/mkdir.js",
      stdoutHas: ["OK: mkdir demo passed"] },
    { file: "examples/timer-objects.js",
      stdoutHas: ["tick 1", "ticker done", "promise timer resolved"] },
    { file: "examples/run.js", args: ["--", "echo", "run_test_ok"],
      stdoutHas: ["run_test_ok", "exit=0"] },
    { file: "examples/tee.js", args: ["--", "echo", "tee_test_ok"],
      stdoutHas: ["tee_test_ok", "exit=0"] },
    { file: "examples/qt-helpers.js",
      stdoutHas: ["now:", "md5(hi):", "(callLater fired)"] },
    { file: "examples/require-demo.js",
      stdoutHas: ["hello, qorejs!", "demo-pkg", "cached same instance: true"] },
    { file: "examples/countdown.js", args: ["2"],
      stdoutHas: ["2", "1", "0", "liftoff"] },
    { file: "examples/clock.qml",
      stdoutHas: ["[1]", "[5]"] },
    { file: "examples/stat.js", args: ["/etc/hostname"],
      stdoutHas: ["path:", "type:", "mtime:", "owner:"] },
    { file: "examples/logrun.js",
      args: [LOG, "-", "--",
             "sh", "-c", "echo hi; echo err 1>&2"],
      stdoutHas: ["exit code:", "stderr merged"] },
    { file: "examples/dbus-query.js", needs: "DBus",
      stdoutHas: ["Session bus ID:", "org.freedesktop.DBus"] },
    { file: "examples/settings.js",
      stdoutHas: ["Settings file:", "Visit:", "Server:", "Keys:"] },
    { file: "examples/hash-file.js",
      args: ["/etc/hostname"],
      stdoutHas: ["/etc/hostname"] },
    { file: "examples/with-tempdir.js",
      stdoutHas: ["Temp dir:", "Files (3)", "Cleaned up."] },
    { file: "examples/atomic-write.js",
      stdoutHas: ["After commit:", "host=new-host", "After cancel", "host=new-host"] },
    { file: "examples/esm-demo.mjs",
      stdoutHas: ["ES module loaded:", "hello qorejs", "Running on:"] },
    { file: "examples/esm-app.mjs",
      stdoutHas: ["qorejs-esm-demo starting at", "hostname:"] },
    { file: "examples/worker-demo.js",
      stdoutHas: ["Worker replied:", "42"] },
    { file: "examples/worker-pool.js",
      stdoutHas: ["worker ", "done; results:"] },
    { file: "examples/sqlite-demo.js", needs: "Sql",
      stdoutHas: ["after insert:", "bob's birthday", "final state:", "carol = 41"] },
    { file: "examples/sqlite-worker.js", needs: "Sql",
      stdoutHas: ["enqueued 4 items", "hello -> HELLO", "qorejs -> QOREJS"] },
    { file: "examples/journal.js", needs: "Sql",
      args: ["add", "example run"],
      stdoutHas: ["added entry"] },
    { file: "examples/proc-snapshot.js", needs: "Sql",
      stdoutHas: ["snapshot:", "top 5 by RSS:", "state counts:"] },
    { file: "examples/locale-table.js",
      stdoutHas: ["locale", "de_DE decimalPoint"] },
    { file: "examples/xml-config.js",
      stdoutHas: ["parsed 4 elements", "device name=\"rpi-cm4\"",
                  "interval=\"60\"", "level=\"dbg\""] },
    { file: "examples/elf-header.js",
      stdoutHas: ["class:", "machine:", "entry:", "data:"] },
    { file: "examples/tui-replay.js",
      stdoutHas: ["after typing 'qore'", "qorejs!"] },
    { file: "examples/remote-screen.js", needs: "Network",
      stdoutHas: ["serving remote-screen.qml", "client received frame",
                  "host resumes"] },
    { file: "examples/tui/multi-remote-screen.js", needs: "Network",
      stdoutHas: ["serving 3 Tui Screens", "session #1 up", "3/3 served",
                  "all sessions served by one process"] },
    { file: "examples/cli-explorer.js",
      stdoutHas: ["[cli] /interface> ", "eth0", "wlan0", "eth1", "running"] },
    // The shared admin tree (examples/wui/admin-tree.js) one-shot: a typed
    // verb with its default, then a refused line exits 1 with the field error.
    { file: "examples/cli-admin.js", needs: "Sql", args: ["/config/device", "restart", "service=ntp"],
      stdoutHas: ["would restart ntp now (demo)"] },
    { file: "examples/cli-admin.js", needs: "Sql", args: ["/config/device", "set", "brightness=150"],
      exitCode: 1, stdoutHas: ["brightness", "above max 100"] },
];

function runExample(spec) {
    if (spec.needs && !new QFileInfo(PLUGINS + spec.needs).exists()) {
        console.log("SKIP: " + spec.file + ": no Qore." + spec.needs);
        return;
    }
    var p = new QProcess();
    var script = __dirname + "/../" + spec.file;
    var allArgs = [script].concat(spec.args || []);

    // Safety timeout
    var timer = setTimeout(function () {
        p.kill();
        console.error("  TIMEOUT:", spec.file);
    }, 5000);

    p.start(BIN, allArgs);
    return signalToPromise(p, "finished").then(function () {
        clearTimeout(timer);
        var out = p.readAllStandardOutput().toString();
        var err = p.readAllStandardError().toString();
        var code = p.exitCode();
        var expected = spec.exitCode || 0;

        t.ok(code === expected, spec.file + " exit=" + code + " want=" + expected);

        var checks = spec.stdoutHas || [];
        for (var i = 0; i < checks.length; i++) {
            t.ok(out.indexOf(checks[i]) !== -1,
                spec.file + " stdout missing '" + checks[i] + "'");
        }
        var errChecks = spec.stderrHas || [];
        for (var j = 0; j < errChecks.length; j++) {
            t.ok(err.indexOf(errChecks[j]) !== -1,
                spec.file + " stderr missing '" + errChecks[j] + "'");
        }
        console.log("  ok:", spec.file);
    });
}

// Run sequentially via promise chain
var chain = Promise.resolve();
for (var i = 0; i < examples.length; i++) {
    (function (spec) {
        chain = chain.then(function () {
            return runExample(spec);
        });
    })(examples[i]);
}

chain.then(function () {
    new QFile(LOG).remove();
    console.log("OK: examples (" + examples.length + " tested)");
    exit(0);
}).then(undefined, function (e) {
    console.error("FAIL:", e.message || e);
    exit(1);
});
