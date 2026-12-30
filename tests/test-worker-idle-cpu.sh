#!/usr/bin/env bash
# A Worker with nothing to do uses no CPU.
set -u
cd "$(dirname "$0")"
QOREJS="${QOREJS_BIN:-../build/qorejs}"

TMPJS=$(mktemp --suffix=.js)
trap "rm -f $TMPJS" EXIT
cat > "$TMPJS" <<'EOF'
var w = new Worker("fixtures/worker-idle.js");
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

# Ticks in a second. In a busy loop it would be 100; up to 25 is allowed.
if (( DELTA > 25 )); then
    echo "FAIL: idle worker consumed $DELTA ticks/s (limit 25, CLK_TCK=$CLK)"
    exit 1
fi
echo "OK: idle worker CPU = $DELTA ticks/s (CLK_TCK=$CLK)"
