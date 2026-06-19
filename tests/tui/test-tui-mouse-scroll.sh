#!/usr/bin/env bash
# v0.8: Mouse scroll event detected via Screen.mousePressed.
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
    os.execvp('$BIN', ['$BIN', 'fixtures/tui-mouse-scroll.qml'])

try:
    tty.setraw(master)
except termios.error:
    pass

buf = b''
time.sleep(0.5)
try:
    while True:
        r, _, _ = select.select([master], [], [], 0.05)
        if r:
            buf += os.read(master, 4096)
        else:
            break
except: pass

# SGR scroll down: ESC[<65;Col;RowM (Cb=65 = scroll + button 1 = down)
os.write(master, b'\x1b[<65;5;3M')

signal.signal(signal.SIGALRM, lambda s,f: (os.kill(pid, signal.SIGKILL), os.waitpid(pid, 0), print('FAIL: timeout'), sys.exit(1)))
signal.alarm(5)
while True:
    r, _, _ = select.select([master], [], [], 0.1)
    if r:
        try:
            buf += os.read(master, 4096)
        except OSError:
            break
    else:
        pid_check, status = os.waitpid(pid, os.WNOHANG)
        if pid_check != 0:
            break
_, status = os.waitpid(pid, os.WNOHANG)
if _ == 0:
    _, status = os.waitpid(pid, 0)
signal.alarm(0)
os.close(master)

if os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0:
    print('OK')
else:
    output = buf.decode('utf-8', errors='replace')
    print('FAIL: exit status ' + str(os.WEXITSTATUS(status) if os.WIFEXITED(status) else status))
    sys.exit(1)
"
