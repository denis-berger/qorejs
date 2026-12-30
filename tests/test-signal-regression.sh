#!/bin/sh
# onSignal("SIGUSR1") must not take SIGUSR2 as well, which would then no longer end the process.
# The helper sends it to itself: it has to die of it.

QOREJS="${QOREJS_BIN:-../build/qorejs}"
HELPER=$(mktemp /tmp/qorejs_sigtest_XXXXXX.js)
trap 'rm -f "$HELPER"' EXIT

cat > "$HELPER" << 'JSEOF'
onSignal("SIGUSR1", function () { exit(0); });

var f = new QFile("/proc/self/stat");
f.open(QIODevice.ReadOnly);
var pid = f.readAll().toString().split(" ")[0];
f.close();

setTimeout(function () {
    var killer = new QProcess();
    killer.start("/bin/kill", ["-USR2", pid]);
    killer.waitForFinished(2000);
    // Reaching here means SIGUSR2 was swallowed (the bug).
    console.error("FAIL: signal_regression — SIGUSR2 was intercepted");
    exit(0);
}, 100);

setTimeout(function () {
    console.error("FAIL: signal_regression — timed out");
    exit(1);
}, 3000);
JSEOF

"$QOREJS" "$HELPER"
status=$?

if [ "$status" -ne 0 ]; then
    echo "OK: signal_regression"
    exit 0
else
    echo "FAIL: signal_regression — process exited 0 (SIGUSR2 was swallowed)"
    exit 1
fi
