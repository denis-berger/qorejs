#!/usr/bin/env dosjs
// QProcess + signalToPromise round-trip. Spec example from CLAUDE.md
// adapted in two ways:
//   1. No top-level `await` — V4 in Qt 6.8 rejects async/await syntax.
//      Promise chain via .then() instead.
//   2. Read exitCode/exitStatus from the process getters rather than the
//      signal's args — V4's JS signal bridge only delivers the first arg
//      of a multi-arg Qt signal. The signal still fires on time; we just
//      pull the values from the QProcess itself.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

// 1. Round-trip stdout/stderr/exit-code via /bin/sh.
const p = new QProcess();
p.start("/bin/sh", ["-c", "echo hi; echo err 1>&2; exit 3"]);

signalToPromise(p, "finished").then(function(){
    assert(p.exitCode()   === 3,                                "exit code 3");
    assert(p.exitStatus() === QProcess.NormalExit,              "NormalExit");
    assert(p.readAllStandardOutput().toString() === "hi\n",     "stdout 'hi\\n'");
    assert(p.readAllStandardError().toString()  === "err\n",    "stderr 'err\\n'");
    return step2();
}).then(step3).then(step4).then(step5).then(step6).then(step7).then(function(){
    console.log("OK: qprocess");
    exit(0);
});

// 2. State enum reachable; NotRunning after finish.
function step2() {
    const p2 = new QProcess();
    p2.start("/bin/sh", ["-c", "exit 0"]);
    assert(p2.state() === QProcess.Starting || p2.state() === QProcess.Running,
           "state is Starting/Running right after start, got " + p2.state());
    return signalToPromise(p2, "finished").then(function(){
        assert(p2.state() === QProcess.NotRunning, "NotRunning after finish");
    });
}

// 3. Failure to start surfaces via errorOccurred signal.
function step3() {
    const p3 = new QProcess();
    p3.start("/no/such/binary/" + Date.now(), []);
    return signalToPromise(p3, "errorOccurred").then(function(args){
        assert(args[0] === QProcess.FailedToStart,
               "FailedToStart, got " + args[0]);
    });
}

// 4. write() + closeWriteChannel() — pipe a string through /bin/cat via stdin.
function step4() {
    const p4 = new QProcess();
    p4.start("/bin/cat", []);
    return signalToPromise(p4, "started").then(function(){
        const msg = "hello stdin\n";
        const b = new Uint8Array(msg.length);
        for (let i = 0; i < msg.length; i++) b[i] = msg.charCodeAt(i);
        const n = p4.write(b.buffer);
        assert(n === msg.length, "write returned " + n);
        p4.closeWriteChannel();
        return signalToPromise(p4, "finished");
    }).then(function(){
        assert(p4.readAllStandardOutput().toString() === "hello stdin\n", "cat echoed stdin");
    });
}

// 5. processId() > 0 while running; kill() yields CrashExit.
function step5() {
    const p5 = new QProcess();
    p5.start("/bin/sleep", ["30"]);
    return signalToPromise(p5, "started").then(function(){
        assert(p5.processId() > 0, "pid > 0: " + p5.processId());
        p5.kill();
        return signalToPromise(p5, "finished");
    }).then(function(){
        assert(p5.exitStatus() === QProcess.CrashExit, "kill → CrashExit: " + p5.exitStatus());
    });
}

// 6. terminate() yields CrashExit (SIGTERM on Linux).
function step6() {
    const p6 = new QProcess();
    p6.start("/bin/sleep", ["30"]);
    return signalToPromise(p6, "started").then(function(){
        p6.terminate();
        return signalToPromise(p6, "finished");
    }).then(function(){
        assert(p6.exitStatus() === QProcess.CrashExit, "terminate → CrashExit: " + p6.exitStatus());
    });
}

// 7. setWorkingDirectory() / workingDirectory() — pwd output matches.
function step7() {
    const p7 = new QProcess();
    p7.setWorkingDirectory("/tmp");
    assert(p7.workingDirectory() === "/tmp", "workingDirectory getter: " + p7.workingDirectory());
    p7.start("/bin/sh", ["-c", "pwd"]);
    return signalToPromise(p7, "finished").then(function(){
        const dir = p7.readAllStandardOutput().toString().trim();
        assert(dir === "/tmp", "pwd output: " + dir);
    });
}
