#!/usr/bin/env bash
# Schema-driven TUI projection (lib/cli-view.qml, driven by cli.runView) — the
# step-6 second front-end over the CLI core, sibling of test-cli-tui.sh. Drives
# the binary through a real pty (isatty() true so the Screen loads) and asserts:
# the tree + a live Table render over the deep-linked node, a `set` form writes
# through (e + type + Enter renames a row), an `add` form adds a row (a + type +
# Enter), and a clean Ctrl-D exit (code 0).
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

# One fresh pty session per flow so they can't interfere (focus/popup state
# leaks across flows otherwise). Returns (code, stripped_vis).
def run(keys):
    pid, fd = pty.fork()
    if pid == 0:
        os.environ["TERM"]="xterm"; os.chdir(HERE); os.execvp(BIN,[BIN,"examples/cli-view.js"])
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH",24,90,0,0))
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
    def send(s,t=0.3): os.write(fd,s); drain(t)
    end=time.time()+20
    while b"eth0" not in out and time.time()<end: drain(0.1)
    drain(0.2)
    for s,t in keys: send(s,t)
    try: _,status=os.waitpid(pid,0); code=os.waitstatus_to_exitcode(status)
    except Exception: code=-1
    return code, re.sub(r'\x1b\[[0-9;? ]*[A-Za-z]','',out.decode('utf-8','replace')).replace('\r','')

# add: name + Enter (the reported crash — Enter must not call the non-Q_INVOKABLE
# focusNext), then a Tab + sentinel "QQ" (if Tab moved focus off the name field,
# "QQ" must NOT append -> "newXQQ" absent — the definitive Tab-works check, since
# a `focus: true` only on one field left Tab cycling a 1-item list). Then Tab to
# OK (Screen's native focus cycling) and Enter to submit.
cA,vA = run([(b"a",0.4),(b"newX",0.3),(b"\r",0.3),(b"\t",0.25),(b"QQ",0.2),
             (b"\t",0.25),(b"\t",0.25),(b"\t",0.25),(b"\r",0.4),
             (b"\x04",0.5)])
# set on row 0: same Tab-to-OK submit path; name field is pre-filled "eth0".
cB,vB = run([(b"e",0.4),(b"ZZZ",0.3),
             (b"\t",0.25),(b"\t",0.25),(b"\t",0.25),(b"\t",0.25),(b"\r",0.4),
             (b"\x04",0.5)])
# add WITHOUT an Enter after the name: type "newZ", Tab straight to OK, Enter.
# Guards the onTextChanged (vs onAccepted) sync — typing then submitting via OK
# (no field-committing Enter) must still land the row and NOT trip "required".
cC,vC = run([(b"a",0.4),(b"newZ",0.3),
             (b"\t",0.25),(b"\t",0.25),(b"\t",0.25),(b"\t",0.25),(b"\r",0.4),
             (b"\x04",0.5)])

nav   = "system" in vA and "interface" in vA            # tree + deep-link render
tbl   = "eth0" in vA and "wlan0" in vA                  # table rows render
notcr = ("TypeError" not in vA+vB+vC) and ("undefined" not in vA+vB+vC)
tabok = "newXQQ" not in vA                              # Tab moved focus off the name field
addok = "newX" in vA                                    # add flow ran end to end
setok = "ZZZeth0" in vB                                 # set flow ran end to end
noent = "newZ" in vC and "required" not in vC           # type-then-OK without Enter
loopok = "Binding loop" not in (vA+vB+vC)               # set form pre-fill must not loop the text binding
print("CODEA=%d CODEB=%d CODEC=%d NAV=%d TBL=%d NOCRASH=%d TAB=%d ADD=%d SET=%d NOENT=%d LOOP=%d"
      % (cA, cB, cC, nav, tbl, notcr, tabok, addok, setok, noent, loopok))
PY
)"

echo "$OUT" | grep -qF "CODEA=0 CODEB=0 CODEC=0 NAV=1 TBL=1 NOCRASH=1 TAB=1 ADD=1 SET=1 NOENT=1 LOOP=1" || {
    echo "FAIL: cli-view smoke ($OUT)"; exit 1; }
echo "OK: cli-view"
exit 0
