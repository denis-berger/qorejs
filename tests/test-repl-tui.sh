#!/usr/bin/env bash
# Tui REPL front-end smoke test (`qorejs -i` on an interactive TTY). Unlike
# test-repl.sh (piped stdin → cooked-mode line reader), this drives the binary
# through a real pseudo-terminal so isatty() is true and the InlineRegion-based
# Tui front-end loads. Asserts: single-line eval, multi-line continuation, a
# clean .exit (exit 0), and that history is persisted to $HOME/.config/qorejs.
#
# Best-effort: needs python3 for pty.fork(); skips (passes) if unavailable.
set -u
BIN="${QOREJS_BIN:-../build/qorejs}"
case "$BIN" in /*) ;; *) BIN="$(cd "$(dirname "$BIN")" && pwd)/$(basename "$BIN")";; esac

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: python3 not available (pty driver)"
    exit 0
fi

HISTHOME="$(mktemp -d)"
trap 'rm -rf "$HISTHOME"' EXIT

printf 'import Tui\nVbox { signal done(var result); Input { focus: true } }\n' > "$HISTHOME/modal.qml"

OUT="$(HOME="$HISTHOME" BIN="$BIN" MODAL="$HISTHOME/modal.qml" python3 - <<'PY'
import os, pty, time, select, re, sys

fd = -1
pid, fd = pty.fork()
if pid == 0:
    os.environ["TERM"] = "xterm"
    os.execvp(os.environ["BIN"], [os.environ["BIN"], "-i"])

# 1+1; a multi-line block (continuation echo); then a readline-chord line —
# type "111", Ctrl-U (0x15) kills it, type "333+333" -> 666 (proves modifier-
# carrying chords reach the Input); Tab-complete "cons" -> "console" and submit
# it (proves Tab is delivered to the Input via acceptsTab and Repl::complete
# extends the prefix); finally Ctrl-D (0x04) quits.
script = [b"1+1\r", b"function f(){\r", b"return 42\r", b"}\r", b"f()\r",
          b"111", b"\x15", b"333+333\r",
          b"cons", b"\t", b"\r",
          b"zeta = 1\r",          # a distinctive history entry
          b"\x12",                # Ctrl-R → enter reverse search
          b"zeta",                # query: matches "zeta = 1", logged to transcript
          b"\r",                  # Enter → recall the match into the input
          b"\r",                  # Enter → submit the recalled line
          b"lost", b"\x03", b"7*60\r",               # Ctrl-C drops the line ...
          b"function g(){\r", b"\x03", b"5*111\r",    # ... a block ...
          b"\x12", b"zeta", b"\x03", b"8*111\r",      # ... and a search, but not the session
          b"tui.open('file://" + os.environ["MODAL"].encode() + b"').catch(e => print('modal ' + e)); 0\r",
          b"\x03", b"9*111\r",                      # ... nor when it ends a modal
          b"\x04"]
out = bytearray()
i = 0
deadline = time.time() + 25
code = -1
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
    elif i < len(script):
        os.write(fd, script[i]); i += 1; time.sleep(0.2)
try:
    _, status = os.waitpid(pid, 0)
    code = os.waitstatus_to_exitcode(status)
except Exception:
    pass

visible = re.sub(r'\x1b\[[0-9;? ]*[A-Za-z]', '', out.decode("utf-8", "replace")).replace('\r', '')
has42 = "42" in visible
hascont = "... " in visible   # multi-line continuation lines echoed to transcript
# Ctrl-U must kill "111" so the remaining "333+333" evaluates to 666. Requiring
# "111333" to be ABSENT is what actually proves the chord fired — "666" alone is
# ambiguous, since 111333+333 == 111666 also contains "666".
has666 = "666" in visible and "111333" not in visible
# Tab must extend "cons" -> "console" and the completed line gets submitted, so
# the transcript echoes "> console" (the Input's text after completion).
hascomp = "> console" in visible
# Ctrl-R reverse-search: "zeta = 1" was submitted once (echo), then the search
# logs the match, then the recall re-submits it (echo) → ≥2 occurrences. Without
# Ctrl-R, "zeta" would be typed+submitted as a bad token, so only the original
# echo (1 occurrence) would appear.
hasrch = visible.count("zeta = 1") >= 2
hasint = all(v in visible for v in ("lost^C", "420", "555", "888", "modal tui.open: interrupted", "999")) and "lost7*60" not in visible
print("CODE=%d HAS42=%d CONT=%d CHORD=%d COMP=%d RCH=%d INT=%d" % (code, has42, hascont, has666, hascomp, hasrch, hasint))
PY
)"

# CODE=0 proves Ctrl-D (0x04) ended the session cleanly; CONT proves multi-line
# input is echoed line-by-line; CHORD proves Ctrl-U reached the Input (modifier
# forwarding) — "111" was killed so "333+333" -> 666 with no "111333" leftover
# (111333+333 == 111666 also contains "666", so the absence check is essential).
# COMP proves Tab completion: "cons" was extended to "console" and submitted.
echo "$OUT" | grep -q "CODE=0 HAS42=1 CONT=1 CHORD=1 COMP=1 RCH=1 INT=1" || {
    echo "FAIL: Tui REPL smoke ($OUT)"; exit 1; }

# History should have been persisted (JSON-encoded, one entry per line).
HIST="$HISTHOME/.config/qorejs/history"
[[ -f "$HIST" ]] || { echo "FAIL: history file not written"; exit 1; }
grep -q '"f()"' "$HIST" || { echo "FAIL: history missing entry"; exit 1; }

echo "OK: repl-tui"
exit 0
