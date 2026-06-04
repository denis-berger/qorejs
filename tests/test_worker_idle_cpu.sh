#!/usr/bin/env bash
# Regression test: an idle Worker must not spin its CPU.
# Spawns a qorejs process that starts a Worker but sends it no work, sleeps
# for ~1.5 s, then exits. CPU time consumed by the worker thread should be
# well under that wall time.
set -u
cd "$(dirname "$0")"
QOREJS="${QOREJS_BIN:-../build/qorejs}"

TMPJS=$(mktemp --suffix=.js)
trap "rm -f $TMPJS" EXIT
cat > "$TMPJS" <<'EOF'
var w = new Worker("fixtures/worker_idle.js");
// Don't send anything — just let it sit. After 1.5s, terminate + exit.
setTimeout(function () {
    w.terminate();
    exit(0);
}, 1500);
EOF

"$QOREJS" "$TMPJS" &
PID=$!

# Wait for the process to settle (worker thread spawned).
sleep 0.3

# Sample total CPU time consumed across all threads of the process. /proc/PID/stat
# fields 14-17 are utime+stime+cutime+cstime in clock ticks.
read_cpu_ticks() {
    awk '{print $14+$15+$16+$17}' "/proc/$1/stat" 2>/dev/null || echo 0
}

START=$(read_cpu_ticks "$PID")
sleep 1
END=$(read_cpu_ticks "$PID")
DELTA=$((END - START))

CLK=$(getconf CLK_TCK)

wait "$PID" 2>/dev/null

# DELTA is in clock ticks over a 1-second window. A busy-looping worker
# would burn ~100 ticks/sec on one CPU. We allow up to 25 (25% CPU) — well
# above the noise floor for an idle event-loop worker but well below
# anything that looks like polling.
if (( DELTA > 25 )); then
    echo "FAIL: idle worker consumed $DELTA ticks/s (limit 25, CLK_TCK=$CLK)"
    exit 1
fi
echo "OK: idle worker CPU = $DELTA ticks/s (CLK_TCK=$CLK)"
