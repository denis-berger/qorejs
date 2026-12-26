#!/usr/bin/env bash
# Ctrl-C in the line CLI (cli.runTui) at a real terminal: it drops what is typed or ends a
# modal, and ends the session only on an empty line. The Screen itself ends the process on
# Ctrl-C unless `quitOnInterrupt` is false; a headless terminal does not show that.
set -u
cd "$(dirname "$0")" || exit 1
BIN="${QOREJS_BIN:-../../build/qorejs}"
command -v python3 >/dev/null 2>&1 || { echo "SKIP: python3 not available (pty driver)"; exit 0; }

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
printf 'import Tui\nVbox { signal done(var result); Input { focus: true } }\n' > "$WORK/modal.qml"
cat > "$WORK/cli.js" <<JS
var cli = require("$PWD/../../lib/cli");
var tree = cli.tree({ a: cli.resource({ schema: { name: "string" }, backend: cli.array([]), verbs: [
    cli.verb("modal", function () {
        tree.openModal("file://$WORK/modal.qml").catch(function (e) { screen.log("modal ended"); });
    }, [])] }) });
var screen = cli.runTui(tree);
JS

BIN="$BIN" SCRIPT="$WORK/cli.js" python3 - <<'PY'
import os, pty, re, select, sys, time

pid, fd = pty.fork()
if pid == 0:
    os.environ["TERM"] = "xterm"
    os.execvp(os.environ["BIN"], [os.environ["BIN"], os.environ["SCRIPT"]])

seen = ""


def wait(text, seconds=8):
    """Reads until `text` is there; takes away what was read up to it."""
    global seen
    end = time.time() + seconds
    while time.time() < end:
        if text in seen:
            seen = seen.split(text, 1)[1]
            return True
        if select.select([fd], [], [], 0.1)[0]:
            try:
                data = os.read(fd, 65536).decode("utf-8", "replace")
            except OSError:
                break
            seen += re.sub(r"\x1b\[[0-9;?<>= ]*[A-Za-z]", "", data)
    return False


def fail(message):
    print("FAIL: " + message)
    try:
        os.kill(pid, 9)
    except ProcessLookupError:
        pass
    sys.exit(1)


def step(keys, text):
    os.write(fd, keys)
    if not wait(text):
        fail("%r: no %r in %r" % (keys, text, seen[-300:]))


if not wait("[cli] />"):
    fail("no prompt: %r" % seen)
step(b"/a add name=lost", "name=lost")
step(b"\x03", "name=lost^C")
step(b"/a add name=kept\r", "kept")
step(b"/a modal\r", "/a modal")
time.sleep(0.5)                                   # the modal comes up in the next turns
step(b"\x03", "modal ended")
step(b"js\r", "js] />")          # the frame before had the "[" there already
step(b"function f() {\r", "... ")
step(b"\x03", "^C")
step(b"6 * 111\r", "666")                         # not a line of the block
step(b".exit\r", "cli] />")
step(b"/a add name=after\r", "after")
os.write(fd, b"\x03")
end = time.time() + 5
while time.time() < end:
    done, status = os.waitpid(pid, os.WNOHANG)
    if done:
        code = os.waitstatus_to_exitcode(status)
        print("OK" if code == 0 else "FAIL: exit code %d" % code)
        sys.exit(code != 0)
    if select.select([fd], [], [], 0.05)[0]:
        try:
            os.read(fd, 65536)
        except OSError:
            time.sleep(0.05)
fail("Ctrl-C on an empty line does not end the session")
PY
