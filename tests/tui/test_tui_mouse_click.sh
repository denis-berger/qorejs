#!/usr/bin/env bash
# v0.8: Mouse click on a Button triggers clicked().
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
    os.execvp('$BIN', ['$BIN', 'fixtures/tui_mouse_click.qml'])

try:
    tty.setraw(master)
except termios.error:
    pass

buf = b''
# Wait for the app to render, then send SGR mouse click
time.sleep(0.5)
try:
    while True:
        r, _, _ = select.select([master], [], [], 0.05)
        if r:
            buf += os.read(master, 4096)
        else:
            break
except: pass

# SGR mouse press: ESC[<Cb;Cx;CyM
# Cb=0 (left button). Button '[ Click ]' at padding=2,
# row=3 (1-based), col around 5 (1-based) = on the text.
os.write(master, b'\x1b[<0;5;3M')

# Read output until process exits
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
        # Check if process exited
        pid_check, status = os.waitpid(pid, os.WNOHANG)
        if pid_check != 0:
            break
_, status = os.waitpid(pid, os.WNOHANG)
if _ == 0:
    _, status = os.waitpid(pid, 0)
signal.alarm(0)
os.close(master)

output = buf.decode('utf-8', errors='replace')
if os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and 'MOUSE_CLICKED' in output:
    print('OK')
else:
    print('FAIL: exit status ' + str(os.WEXITSTATUS(status) if os.WIFEXITED(status) else status) + ' output: ' + repr(output[:400]))
    sys.exit(1)
"
