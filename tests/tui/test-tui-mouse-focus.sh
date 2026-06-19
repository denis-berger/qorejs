#!/usr/bin/env bash
# v0.8: Clicking a focusable widget moves focus to it (click-to-focus).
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
    os.execvp('$BIN', ['$BIN', 'fixtures/tui-mouse-focus.qml'])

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
            # SGR press: ESC[<0;col;rowM. Button B at row=3 (1-based), col=2.
            os.write(master, b'\x1b[<0;2;3M')
            sent = True
    pid_check, status = os.waitpid(pid, os.WNOHANG)
    if pid_check != 0:
        break

signal.signal(signal.SIGALRM, lambda s,f: (os.kill(pid, signal.SIGKILL), os.waitpid(pid, 0), print('FAIL: timeout'), sys.exit(1)))
signal.alarm(5)
pid_check, status = os.waitpid(pid, os.WNOHANG)
if pid_check == 0:
    _, status = os.waitpid(pid, 0)
signal.alarm(0)
os.close(master)

output = buf.decode('utf-8', errors='replace')
if os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and 'FOCUS_OK' in output:
    print('OK')
else:
    print('FAIL: exit status ' + str(status) + ' output: ' + repr(output[:400]))
    sys.exit(1)
"
