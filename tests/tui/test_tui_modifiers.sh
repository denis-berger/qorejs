#!/usr/bin/env bash
# Test that lastModifiers correctly reports Ctrl and Alt modifiers.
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
    os.execvp('$BIN', ['$BIN', 'fixtures/tui_modifiers.qml'])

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
            # Ctrl+A = 0x01
            os.write(master, b'\x01')
            time.sleep(0.2)
            # Alt+x = ESC then 'x'
            os.write(master, b'\x1bx')
            sent = True

# Drain
time.sleep(0.5)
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

plain_out = buf.decode('utf-8', errors='replace')
if os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0:
    if 'CTRL_OK' in plain_out and 'ALT_OK' in plain_out:
        print('OK')
    else:
        print('FAIL: modifier checks did not pass')
        print('Output: ' + repr(plain_out[-300:]))
        sys.exit(1)
else:
    print('FAIL: exit status ' + str(status))
    print('Output: ' + repr(plain_out[-300:]))
    sys.exit(1)
"
