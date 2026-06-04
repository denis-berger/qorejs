#!/usr/bin/env bash
# Test key parser: send various byte sequences and verify correct parsing.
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
    os.execvp('$BIN', ['$BIN', 'fixtures/tui_keys.qml'])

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
            os.write(master, b'a')
            time.sleep(0.1)
            os.write(master, b'\x1b[A')
            time.sleep(0.1)
            os.write(master, b'\x1b[1;5A')
            time.sleep(0.1)
            os.write(master, b'\r')
            sent = True

# Read remaining output
try:
    for _ in range(10):
        r, _, _ = select.select([master], [], [], 0.2)
        if r:
            buf += os.read(master, 4096)
except OSError:
    pass

sys.stderr.write('SENT: ' + str(sent) + '\n')
sys.stderr.write('PLAIN: ' + repr(plain[-200:]) + '\n')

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
" 2>&1
