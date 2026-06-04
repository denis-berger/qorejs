#!/usr/bin/env qorejs
// Test onSignal — send SIGUSR1 to self, verify callback fires.
function assert(c, m) { if (!c) { console.error("FAIL:", m); exit(1); } }

// Get our own PID via /proc/self.
var f = new QFile("/proc/self/stat");
f.open(QIODevice.ReadOnly);
var pid = f.readAll().toString().split(" ")[0];
f.close();

onSignal("SIGUSR1", function () {
    console.log("SIGUSR1 received");
    exit(0);
});

// Send signal after a short delay.
setTimeout(function () {
    var killer = new QProcess();
    killer.start("/bin/kill", ["-USR1", pid]);
    killer.waitForFinished(2000);
}, 100);

// Safety timeout.
setTimeout(function () {
    console.error("FAIL: SIGUSR1 never received");
    exit(1);
}, 3000);
