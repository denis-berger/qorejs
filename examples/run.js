#!/usr/bin/env qorejs
// Wrap a command, capture stdout/stderr, report rc — the classic
// embedded-Linux scripting pattern.
//
//   qorejs examples/run.js -- ls /etc
//   qorejs examples/run.js -- sh -c 'echo hi; echo err 1>&2; exit 2'
if (argv.length < 3 || argv[1] !== "--") {
    console.error("usage: qorejs examples/run.js -- <cmd> [args...]");
    exit(2);
}
const [cmd, ...args] = argv.slice(2);

const p = new QProcess();
p.start(cmd, args);

signalToPromise(p, "finished").then(function(){
    const code   = p.exitCode();
    const status = p.exitStatus();
    const out    = p.readAllStandardOutput().toString();
    const err    = p.readAllStandardError().toString();

    if (out) process_write("stdout", out);
    if (err) process_write("stderr", err);
    console.log(`exit=${code} status=${status === QProcess.NormalExit ? "normal" : "crash"}`);
    exit(code);
});

function process_write(label, s) {
    s.split("\n").filter(l => l.length).forEach(l => console.log(`[${label}] ${l}`));
}
