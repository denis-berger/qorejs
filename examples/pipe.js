#!/usr/bin/env dosjs
// Pipe data to a subprocess via stdin, capture the result.
// Showcases: QProcess write/closeWriteChannel + signalToPromise.
//
//   dosjs examples/pipe.js
const p = new QProcess();
p.start("/bin/sh", ["-c", "cat | tr a-z A-Z"]);

p.write("hello from dosjs\n");
p.write("qprocess stdin works\n");
p.closeWriteChannel();

signalToPromise(p, "finished").then(function () {
    console.log(p.readAllStandardOutput().toString());
    exit(p.exitCode());
});
