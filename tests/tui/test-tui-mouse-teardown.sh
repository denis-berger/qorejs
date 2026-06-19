#!/usr/bin/env bash
# v0.8: a mouse-enabled Screen must disable SGR mouse tracking on exit.
# The QQmlEngine (and thus the Screen) is intentionally leaked, so ~TuiScreenBase
# never runs; the disable sequences (?1006l / ?1002l) must come from the shared
# raw-mode restore path (atexit / signal handlers). Without that, the terminal
# keeps reporting mouse events as stray input after the program exits.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: 'python3' not available"
    exit 0
fi

python3 -c "
import pty, os, time, select, sys, re, signal

pid, master = pty.fork()
if pid == 0:
    os.execvp('$BIN', ['$BIN', 'fixtures/tui-mouse-teardown.qml'])

buf = b''
sent = False
deadline = time.time() + 5
while time.time() < deadline:
    r, _, _ = select.select([master], [], [], 0.2)
    if r:
        try:
            chunk = os.read(master, 4096)
        except OSError:
            break
        buf += chunk
        plain = re.sub(rb'\x1b\[[?]*[0-9;]*[a-zA-Z]', b'', buf)
        if b'MOUSE_TEARDOWN_READY' in plain and not sent:
            time.sleep(0.3)
            os.write(master, b'\x03')
            sent = True

def alarm_handler(signum, frame):
    os.kill(pid, signal.SIGKILL)
    os.waitpid(pid, 0)
    print('FAIL: timeout')
    sys.exit(1)

signal.signal(signal.SIGALRM, alarm_handler)
signal.alarm(3)
_, status = os.waitpid(pid, 0)
signal.alarm(0)

# Drain anything written during teardown (mouse disable is emitted on exit).
try:
    while True:
        r, _, _ = select.select([master], [], [], 0.2)
        if not r:
            break
        chunk = os.read(master, 4096)
        if not chunk:
            break
        buf += chunk
except OSError:
    pass
os.close(master)

if not (os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0):
    print('FAIL: unexpected exit status ' + str(status))
    sys.exit(1)

# Mouse tracking must have been enabled while running...
if b'\x1b[?1002h' not in buf:
    print('FAIL: mouse tracking never enabled (no ?1002h)')
    sys.exit(1)
# ...and disabled on exit.
if b'\x1b[?1002l' not in buf or b'\x1b[?1006l' not in buf:
    print('FAIL: mouse tracking not disabled on exit; output=' + repr(buf[-120:]))
    sys.exit(1)

print('OK')
"
