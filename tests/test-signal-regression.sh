#!/bin/sh
# Regression: onSignal("SIGUSR1") must not intercept SIGUSR2.
# Before the fix, the first onSignal() call installed handlers for all five
# signals, so SIGUSR2 would be silently swallowed instead of terminating
# the process. After the fix, only SIGUSR1 is intercepted.
#
# Strategy: run a helper script that registers only SIGUSR1, then sends
# SIGUSR2 to itself. SIGUSR2's default action is to terminate the process,
# so the script should exit non-zero (killed by signal). If the bug is
# present, SIGUSR2 is swallowed and the script exits 0 (the FAIL branch).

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
