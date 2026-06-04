#!/usr/bin/env bash
# Test an Input keeps focus on arrow keys (consumes them); Tab still moves out.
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
    os.execvp('$BIN', ['$BIN', 'fixtures/tui_arrow_input.qml'])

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
            os.write(master, b'\x1b[C'); time.sleep(0.1)   # Right: cursor, focus stays
            os.write(master, b'\t');     time.sleep(0.1)   # Tab: -> Button
            os.write(master, b'\r')                        # Enter: click + dump
            sent = True

try:
    for _ in range(10):
        r, _, _ = select.select([master], [], [], 0.2)
        if r:
            buf += os.read(master, 4096)
except OSError:
    pass

signal.signal(signal.SIGALRM, lambda s,f: (os.kill(pid, signal.SIGKILL), os.waitpid(pid, 0), print('FAIL: timeout'), sys.exit(1)))
signal.alarm(5)
_, status = os.waitpid(pid, 0)
signal.alarm(0)
os.close(master)

if not (os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0):
    print('FAIL: exit status ' + str(status))
    sys.exit(1)

plain = buf.decode('utf-8', errors='replace')
if 'ARROW_INPUT_OK' in plain:
    print('OK')
else:
    print('FAIL: Input lost focus on arrow, or Tab failed')
    print('Output: ' + repr(plain[-300:]))
    sys.exit(1)
"
