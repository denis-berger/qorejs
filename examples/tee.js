#!/usr/bin/env qorejs
// Run a command and echo stderr inline (like `tee` for diagnostics).
// Showcases: QProcess error-path APIs — error(), errorString(),
//            readAllStandardError(), state enum, exitStatus.
//
//   qorejs examples/tee.js -- ls /no/such/dir     # non-zero exit + stderr
//   qorejs examples/tee.js -- echo hello           # success
if (argv.length < 3 || argv[1] !== "--") {
    console.error("usage: qorejs examples/tee.js -- <cmd> [args...]");
    exit(2);
}
var cmd = argv[2];
var args = argv.slice(3);

var p = new QProcess();

// Capture errors from the process object itself (e.g. command not found)
p.errorOccurred.connect(function (err) {
    console.error("[process error]", p.errorString(), "(code:" + err + ")");
});

p.start(cmd, args);

signalToPromise(p, "finished").then(function () {
    var out = p.readAllStandardOutput().toString();
    var err = p.readAllStandardError().toString();
    var code = p.exitCode();
    var status = p.exitStatus();

    if (out) console.log(out.replace(/\n$/, ""));
    if (err) console.error(err.replace(/\n$/, ""));

    console.log("state=" + p.state()
        + " exit=" + code
        + " status=" + (status === QProcess.NormalExit ? "normal" : "crash"));
    exit(code);
});
