#!/usr/bin/env bash
# JS→QML "modal, then resume" smoke test: a plain JS script (examples/tui-dialog.js)
# pops up a Tui modal dialog (examples/dialog.qml) via Qt.createComponent, awaits
# the choice, then pops up a SECOND dialog — proving that destroying the first
# Screen restores the terminal AND frees the one-Screen-per-process slot.
#
# Driven through a real pseudo-terminal so isatty() is true and the Screen seizes
# the terminal (as it would for a user). We answer dialog 1 with Enter (OK -> true)
# and dialog 2 with Tab+Enter (move to Cancel -> false), then assert both answers
# and a clean exit 0.
#
# Best-effort: needs python3 for pty.fork(); skips (passes) if unavailable.
set -u
BIN="${QOREJS_BIN:-../build/qorejs}"
case "$BIN" in /*) ;; *) BIN="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")";; esac
SCRIPT="$(cd "$(dirname "$0")/../examples" && pwd)/tui-dialog.js"

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: python3 not available (pty driver)"
    exit 0
fi

OUT="$(BIN="$BIN" SCRIPT="$SCRIPT" python3 - <<'PY'
import os, pty, time, select, re

pid, fd = pty.fork()
if pid == 0:
    os.environ["TERM"] = "xterm"
    os.execvp(os.environ["BIN"], [os.environ["BIN"], os.environ["SCRIPT"]])

out = bytearray()
deadline = time.time() + 15
code = -1
sent_first = sent_second = False

def visible():
    return re.sub(r'\x1b\[[0-9;? ]*[A-Za-z]', '',
                  out.decode("utf-8", "replace")).replace('\r', '')

while time.time() < deadline:
    r, _, _ = select.select([fd], [], [], 0.3)
    if r:
        try:
            data = os.read(fd, 4096)
        except OSError:
            data = b""
        if not data:
            break
        out += data
    v = visible()
    # Dialog 1 is up once its question renders → confirm with Enter (OK -> true).
    if not sent_first and "Delete the file" in v:
        time.sleep(0.2); os.write(fd, b"\r"); sent_first = True; time.sleep(0.2)
    # Dialog 2 is up once "Really quit" renders → Tab to Cancel, Enter (-> false).
    elif sent_first and not sent_second and "Really quit" in v:
        time.sleep(0.2); os.write(fd, b"\t"); time.sleep(0.2)
        os.write(fd, b"\r"); sent_second = True; time.sleep(0.2)

try:
    _, status = os.waitpid(pid, 0)
    code = os.waitstatus_to_exitcode(status)
except Exception:
    pass

v = visible()
first  = 1 if "first answer: true"   in v else 0
second = 1 if "second answer: false" in v else 0
print("CODE=%d FIRST=%d SECOND=%d" % (code, first, second))
PY
)"

echo "$OUT" | grep -q "CODE=0 FIRST=1 SECOND=1" || {
    echo "FAIL: tui-dialog ($OUT)"; exit 1; }

echo "OK: tui-dialog"
exit 0
