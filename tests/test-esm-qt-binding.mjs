// Use Qt bindings + signalToPromise from inside an ES module. The
// existing test-esm-globals.mjs only verifies they're defined; this
// confirms they actually work under module scope.
var p = new QProcess();
p.start("/bin/sh", ["-c", "echo hi-from-esm"]);
signalToPromise(p, "finished").then(function () {
    var out = p.readAllStandardOutput().toString();
    if (out !== "hi-from-esm\n") {
        console.error("FAIL: stdout=" + JSON.stringify(out));
        exit(1);
    }
    console.log("esm qt binding: OK");
    exit(0);
});
