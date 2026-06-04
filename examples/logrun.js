#!/usr/bin/env qorejs
// Run a command and redirect its streams to log files — the classic
// "schedule a job, capture output" embedded-Linux pattern.
//
// Showcases: QProcess.setStandardOutputFile / setStandardErrorFile,
//            QProcess.setProcessChannelMode(MergedChannels) when stderr
//            should be folded into the same file.
//
//   qorejs examples/logrun.js /tmp/out.log /tmp/err.log -- ls /etc /nope
//   qorejs examples/logrun.js /tmp/all.log - -- sh -c 'echo o; echo e 1>&2'
//
// Pass "-" for the stderr log to merge stderr into the stdout log.
var dashIdx = argv.indexOf("--");
if (dashIdx < 3 || argv.length < dashIdx + 2) {
    console.error("usage: qorejs examples/logrun.js <out.log> <err.log|-> -- <cmd> [args...]");
    exit(2);
}
var outLog = argv[1];
var errLog = argv[2];
var cmd    = argv[dashIdx + 1];
var args   = argv.slice(dashIdx + 2);

var p = new QProcess();
p.setStandardOutputFile(outLog);
if (errLog === "-") {
    p.setProcessChannelMode(QProcess.MergedChannels);
} else {
    p.setStandardErrorFile(errLog);
}
p.start(cmd, args);

signalToPromise(p, "finished").then(function () {
    console.log("cmd:       ", cmd, args.join(" "));
    console.log("exit code: ", p.exitCode());
    console.log("stdout log:", outLog);
    console.log(errLog === "-" ? "(stderr merged into stdout log)"
                               : "stderr log: " + errLog);
    exit(p.exitCode());
});
