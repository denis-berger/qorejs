#!/usr/bin/env bash
# Test focus navigation: Tab moves focus between items, key events go to
# the focused item.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: 'python3' not available"
    exit 0
fi

python3 -c "
import pty, os, time, select, sys, re, signal, termios, tty

pid, master = pty.fork()
if pid == 0:
    os.execvp('$BIN', ['$BIN', 'fixtures/tui_focus.qml'])

try:
    tty.setraw(master)
except termios.error:
    pass

buf = b''
sent = False
deadline = time.time() + 8
while time.time() < deadline:
    r, _, _ = select.select([master], [], [], 0.2)
    if r:
        try:
            chunk = os.read(master, 4096)
        except OSError:
            break
        buf += chunk
        plain = re.sub(rb'\x1b\[[?]*[0-9;]*[a-zA-Z]', b'', buf)
        if b'READY' in plain and not sent:
            time.sleep(0.3)
            # 'x' goes to first focused item
            os.write(master, b'x')
            time.sleep(0.1)
            # Tab moves focus to second item
            os.write(master, b'\t')
            time.sleep(0.1)
            # 'y' goes to second item
            os.write(master, b'y')
            time.sleep(0.1)
            # Enter triggers exit(0)
            os.write(master, b'\r')
            sent = True

signal.signal(signal.SIGALRM, lambda s,f: (os.kill(pid, signal.SIGKILL), os.waitpid(pid, 0), print('FAIL: timeout'), sys.exit(1)))
signal.alarm(5)
_, status = os.waitpid(pid, 0)
signal.alarm(0)
os.close(master)

if os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0:
    print('OK')
else:
    print('FAIL: exit status ' + str(status))
    sys.exit(1)
"
