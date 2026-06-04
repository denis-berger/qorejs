#!/usr/bin/env qorejs
// Pipe data to a subprocess via stdin, capture the result.
// Showcases: QProcess write/closeWriteChannel + signalToPromise.
//
//   qorejs examples/pipe.js
const p = new QProcess();
p.start("/bin/sh", ["-c", "cat | tr a-z A-Z"]);

p.write("hello from qorejs\n");
p.write("qprocess stdin works\n");
p.closeWriteChannel();

signalToPromise(p, "finished").then(function () {
    console.log(p.readAllStandardOutput().toString());
    exit(p.exitCode());
});
