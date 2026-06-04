#!/usr/bin/env bash
# v0.7 milestone 6: Input Home/End navigation — type "abc", Home, "X", End, "Y", verify "XabcY".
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
    os.execvp('$BIN', ['$BIN', 'fixtures/tui_input_nav.qml'])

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
            os.write(master, b'abc')
            time.sleep(0.1)
            os.write(master, b'\x1b[H')  # Home
            time.sleep(0.1)
            os.write(master, b'X')
            time.sleep(0.1)
            os.write(master, b'\x1b[F')  # End
            time.sleep(0.1)
            os.write(master, b'Y')
            time.sleep(0.1)
            os.write(master, b'\r')
            sent = True

signal.signal(signal.SIGALRM, lambda s,f: (os.kill(pid, signal.SIGKILL), os.waitpid(pid, 0), print('FAIL: timeout'), sys.exit(1)))
signal.alarm(5)
_, status = os.waitpid(pid, 0)
signal.alarm(0)
os.close(master)

output = buf.decode('utf-8', errors='replace')
if os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and 'INPUT_NAV_OK' in output:
    print('OK')
else:
    print('FAIL: exit status ' + str(status) + ' output: ' + repr(output[:200]))
    sys.exit(1)
"
