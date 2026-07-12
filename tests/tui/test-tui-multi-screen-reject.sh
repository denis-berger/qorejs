#!/usr/bin/env bash
# §6 invariant: the controlling terminal stays a singleton. The registry relaxes
# one-per-process to one-per-CONTROLLING-terminal (test-tui-multi-screen.sh
# proves StreamTty/Buffer screens multiply); this proves a SECOND
# controlling-terminal Screen is still rejected. Driven through a real pty so
# isatty() is true and the first Screen selects LocalTtyAnsiTty
# (ownsControllingTerminal()==true). The fixture detects the reject via the
# rejected Screen's columns staying 0 (initTerminal bailed) while A is live.
#
# Best-effort: needs python3 for pty.fork(); skips (passes) if unavailable.
set -u
BIN="${QOREJS_BIN:-../../build/qorejs}"
case "$BIN" in /*) ;; *) BIN="$(cd "$(dirname "$0")/$(dirname "$BIN")" && pwd)/$(basename "$BIN")";; esac
FIX="$(cd "$(dirname "$0")/fixtures" && pwd)/multi-screen-reject.qml"

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: python3 not available (pty driver)"; exit 0
fi

OUT="$(BIN="$BIN" FIX="$FIX" timeout 25 python3 - <<'PY'
import os, pty, time, select, re
pid, fd = pty.fork()
if pid == 0:
    os.environ["TERM"] = "xterm"
    os.execvp(os.environ["BIN"], [os.environ["BIN"], os.environ["FIX"]])
out = bytearray(); deadline = time.time() + 15; code = -1
while time.time() < deadline:
    r,_,_ = select.select([fd],[],[],0.3)
    if r:
        try: data = os.read(fd, 4096)
        except OSError: data = b""
        if not data: break
        out += data
try:
    _, status = os.waitpid(pid, 0); code = os.waitstatus_to_exitcode(status)
except Exception: pass
v = re.sub(r'\x1b\[[0-9;? ]*[A-Za-z]', '', out.decode('utf-8','replace')).replace('\r','')
print("CODE=%d %s" % (code, "REJECT_OK" if "REJECT_OK" in v else "REJECT_FAIL"))
PY
)"

echo "$OUT" | grep -q "CODE=0 REJECT_OK" || {
    echo "FAIL: multi-screen-reject ($OUT)"; exit 1; }

echo "OK"
