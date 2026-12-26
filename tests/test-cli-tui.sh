#!/usr/bin/env bash
# Tui line front-end for the hierarchical CLI framework (lib/cli-tui.qml, driven
# by cli.runTui). Sibling of test-repl-tui.sh: drives the binary through a real
# pty so isatty() is true and the InlineRegion front-end loads over the CLI core.
# Asserts: silent navigation (prompt reflects the cd'd path), `print` table,
# `add` (a new row), `?` help, Tab completion (extends "sys" -> "system" and
# submitting navigates), and a clean Ctrl-D exit (code 0).
#
# Best-effort: needs python3 for pty.fork(); skips (passes) if unavailable.
set -u
BIN="${QOREJS_BIN:-../build/qorejs}"
case "$BIN" in /*) ;; *) BIN="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")";; esac
HERE="$(cd "$(dirname "$0")/.." && pwd)"   # repo root (examples/, lib/ live here)

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: python3 not available (pty driver)"
    exit 0
fi

OUT="$(BIN="$BIN" HERE="$HERE" python3 - <<'PY'
import os, pty, time, select, re, struct, fcntl, termios
BIN=os.environ["BIN"]; HERE=os.environ["HERE"]
pid, fd = pty.fork()
if pid == 0:
    os.environ["TERM"]="xterm"
    os.chdir(HERE)
    os.execvp(BIN,[BIN,"examples/cli-tui.js"])
fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH",24,80,0,0))
out=bytearray()
def drain(t):
    end=time.time()+t
    while time.time()<end:
        r,_,_=select.select([fd],[],[],0.1)
        if r:
            try: d=os.read(fd,4096)
            except OSError: d=b""
            if not d: return
            out.extend(d)
end=time.time()+20
while b"cli]" not in out and time.time()<end: drain(0.1)
drain(0.2)
# sys<TAB> -> system, Enter navigates; then back to /, into /interface, print,
# add a row, print again, ? help; Ctrl-D quits.
for s in [b"sys", b"\t", b"\r",
          b"/interface\r", b"print\r",
          b"add name=eth1 type=ethernet running=true\r",
          b"print\r", b"?\r"]:
    os.write(fd,s); drain(0.4)
os.write(fd,b"\x04"); drain(0.6)
try:
    _,status=os.waitpid(pid,0); code=os.waitstatus_to_exitcode(status)
except Exception: code=-1
vis=re.sub(r'\x1b\[[0-9;? ]*[A-Za-z]','',out.decode('utf-8','replace')).replace('\r','')
nav   = "/system>" in vis                 # Tab extended sys->system, nav worked
tbl   = "eth0" in vis and "ethernet" in vis and "wlan0" in vis
added = "eth1" in vis
helpc = "print" in vis and "add" in vis and "remove" in vis
print("CODE=%d NAV=%d TBL=%d ADD=%d HELP=%d" % (code, nav, tbl, added, helpc))
PY
)"

echo "$OUT" | grep -q "CODE=0 NAV=1 TBL=1 ADD=1 HELP=1" || {
    echo "FAIL: cli-tui smoke ($OUT)"; exit 1; }
echo "OK: cli-tui"
exit 0
