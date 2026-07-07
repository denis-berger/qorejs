#!/usr/bin/env bash
# LogView (lib/log-view) — a level-colored, filterable log viewer composed over
# Tui + bound to the Log ring via the Log.logged change signal. Driven under a
# pty; the terminal screen is reconstructed with pyte so diff-frame cell writes
# (and the stderr chain interleaving on the alt-screen — §7) don't defeat a
# naive substring scrape.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: 'python3' not available"; exit 0
fi
if ! python3 -c "import pyte" >/dev/null 2>&1; then
    echo "SKIP: python3 'pyte' module not available (pip install pyte)"; exit 0
fi

# Render a fixture under a pty, reconstruct the final screen with pyte, and
# print the non-blank rows INSIDE the LogView border (between the ┌ and └ rows).
render() {
    python3 - "$1" <<'PY'
import pty, os, select, sys, time
import pyte

fixture = sys.argv[1]
binp = os.environ.get("QOREJS_BIN", "../../build/qorejs")

pid, master = pty.fork()
if pid == 0:
    os.execvp(binp, [binp, fixture])

buf = b''
deadline = time.time() + 6
while time.time() < deadline:
    r, _, _ = select.select([master], [], [], 0.2)
    if r:
        try:
            chunk = os.read(master, 4096)
        except OSError:
            break
        if not chunk:
            break
        buf += chunk

screen = pyte.Screen(120, 30)
stream = pyte.ByteStream(screen)
stream.feed(buf)

inside = False
for line in screen.display:
    s = line.rstrip()
    if s.startswith("┌"):      # ┌ top border → LogView starts
        inside = True; continue
    if s.startswith("└"):      # └ bottom border → LogView ends
        inside = False; continue
    if inside:
        # strip the │ side borders and surrounding space
        print(s.strip("│").strip())
PY
}

fails=0

# --- 1. default view: all three records, level-tagged, in order ---
out=$(render fixtures/tui-logview.qml)
echo "$out" | grep -q '^\[INF\] \[net\] hello world$'  || { echo "FAIL: INF line missing"; fails=$((fails+1)); }
echo "$out" | grep -q '^\[WRN\] \[net\] careful now$'  || { echo "FAIL: WRN line missing"; fails=$((fails+1)); }
echo "$out" | grep -q '^\[ERR\] \[db\] boom$'          || { echo "FAIL: ERR line missing"; fails=$((fails+1)); }

# --- 2. filtered view: categoryFilter="net" + minLevel="wrn" → only net WRN ---
out=$(render fixtures/tui-logview-filter.qml)
echo "$out" | grep -q 'kept net warning'    || { echo "FAIL: filtered WRN line missing"; fails=$((fails+1)); }
echo "$out" | grep -q 'hidden by level'     && { echo "FAIL: level filter should hide net INF"; fails=$((fails+1)); }
echo "$out" | grep -q 'hidden by category'  && { echo "FAIL: category filter should hide db ERR"; fails=$((fails+1)); }

# --- 3. follow-tail + showTime: 30 records into a 4-row viewport ---
#   The newest (#29) must be on screen, an early one (#0) scrolled off, and each
#   line must carry a [HH:mm:ss] time column (showTime).
out=$(render fixtures/tui-logview-follow.qml)
echo "$out" | grep -q 'event #29'                     || { echo "FAIL: follow should show newest record"; fails=$((fails+1)); }
echo "$out" | grep -q 'event #0\b'                    && { echo "FAIL: follow should scroll oldest off-screen"; fails=$((fails+1)); }
echo "$out" | grep -qE '\[[0-9]{2}:[0-9]{2}:[0-9]{2}\] \[INF\]' || { echo "FAIL: showTime column missing"; fails=$((fails+1)); }

if [[ "$fails" -eq 0 ]]; then echo "ok: test-tui-logview"; exit 0; fi
echo "FAIL: test-tui-logview ($fails assertion(s))"
exit 1
