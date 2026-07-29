#!/usr/bin/env bash
# `tui.open(url, props)` from a line typed at `qorejs -i`: the prompt is swapped
# for a fullscreen modal in the SAME engine, the modal's done(result) settles
# the promise, and the prompt comes back usable. Also covers the two rejection
# paths (unresolvable component, nesting) and the modal contract check.
#
# PTY-driven with content-triggered sends (the test-tui-dialog.sh shape), not
# the drain-then-send pacing of test-repl-tui.sh: the interesting moments here
# are marked by text the modal prints.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
BIN="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")"
MODAL="$(pwd)/fixtures/repl-modal.qml"

command -v python3 >/dev/null 2>&1 || { echo "SKIP: python3 not found"; exit 0; }

python3 - "$BIN" "$MODAL" <<'PY'
import os, pty, re, select, sys, time

BIN, MODAL = sys.argv[1], sys.argv[2]

pid, fd = pty.fork()
if pid == 0:
    os.environ["TERM"] = "xterm"
    os.execvp(BIN, [BIN, "-i"])

# Each step: (trigger substring or None, bytes to send). A trigger is matched
# against output produced SINCE THE STEP BECAME ACTIVE — the screen is re-emitted
# in full on every frame, so matching the whole transcript would re-fire on an
# old frame. None means "the pty went quiet", which paces the plain input lines.
#
# Markers are CONCATENATED in the submitted source ("REJ"+"ECT1"): the pty echoes
# every keystroke, so a literal marker in the typed line would satisfy its own
# trigger before the code ever ran.
steps = [
    (None,           b'tui.open("%s").then(function(r){ console.log("PIC" + "KED " + r) })\r' % MODAL.encode()),
    ("MODAL READY",  b"a"),
    ("PICKED alpha", b'1+1\r'),
    (None,           b'tui.open("no-such.qml").then(null, function(e){ console.log("REJ" + "ECT1 " + e) })\r'),
    # Nesting is refused: m_busy is set synchronously by the first request(), so
    # the second open on the same line rejects while the first is still starting.
    ("REJECT1",      b'tui.open("%s"); tui.open("%s").then(null, function(e){ console.log("REJ" + "ECT2 " + e) })\r'
                         % (MODAL.encode(), MODAL.encode())),
    # The first open is still pending and its modal is now up — Esc exercises the
    # modal's own cancel path. The rejection's console.log lands while the modal
    # holds the screen, so it is BUFFERED and only replays after this Esc; that
    # replay is what the REJECT2 assertion below actually proves.
    ("MODAL READY",  b"\x1b"),
    (None,           b'.exit\r'),
]

buf = b""
i = 0
mark = 0          # where the active step's window into `buf` starts
deadline = time.time() + 30
while i < len(steps) and time.time() < deadline:
    trigger, payload = steps[i]
    r, _, _ = select.select([fd], [], [], 0.4)
    if r:
        try:
            d = os.read(fd, 65536)
        except OSError:
            break
        if not d:
            break
        buf += d
        if trigger is not None and trigger in buf[mark:].decode("utf8", "replace"):
            time.sleep(0.3)
            os.write(fd, payload)
            i += 1
            mark = len(buf)
    elif trigger is None:
        os.write(fd, payload)
        i += 1
        time.sleep(0.3)
        mark = len(buf)

# Drain whatever is left.
end = time.time() + 3
while time.time() < end:
    r, _, _ = select.select([fd], [], [], 0.3)
    if not r:
        break
    try:
        d = os.read(fd, 65536)
    except OSError:
        break
    if not d:
        break
    buf += d
os.close(fd)
_, status = os.waitpid(pid, 0)
code = os.waitstatus_to_exitcode(status)

raw = buf.decode("utf8", "replace")
flat = re.sub(r"\x1b\[[0-9;? ]*[A-Za-z]", "", raw)

fails = []
# The alt-screen enter/leave is the placement flip: the modal took the whole
# terminal and gave it back.
if "?1049h" not in raw: fails.append("no alt-screen enter")
if "?1049l" not in raw: fails.append("no alt-screen restore")
if "MODAL READY" not in flat: fails.append("modal never rendered")
if "PICKED alpha" not in flat: fails.append("promise never resolved with the modal result")
# The prompt must be genuinely usable again, not merely visible.
if not re.search(r"\b2\b", flat.split("PICKED alpha", 1)[-1]):
    fails.append("prompt unusable after the modal (1+1 did not evaluate)")
if "REJECT1" not in flat: fails.append("unresolvable component did not reject")
if "REJECT2" not in flat: fails.append("nested tui.open did not reject")
if code != 0: fails.append("exit code %s" % code)

if fails:
    sys.stdout.write("FAIL: " + "; ".join(fails) + "\n")
    sys.stdout.write("--- transcript tail ---\n" + flat[-6000:] + "\n")
    sys.exit(1)
sys.stdout.write("OK\n")
PY
