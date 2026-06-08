#!/usr/bin/env bash
# v0.11 step 4: QML Input behavior — typing updates text, Enter fires accepted(),
# and the focused widget drives the hardware cursor (ESC[5 q insert-mode bar).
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
    os.execvp('$BIN', ['$BIN', 'fixtures/tui_qml_input_type.qml'])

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
            os.write(master, b'hi\r')   # type 'hi' then Enter
            sent = True
        if b'INPUT_TYPE_OK' in plain or b'FAIL' in plain:
            break

time.sleep(0.3)
try:
    for _ in range(5):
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

plain = re.sub(rb'\x1b\[[?]*[0-9;]*[a-zA-Z]', b'', buf)
ok = os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0 and b'INPUT_TYPE_OK' in plain
has_cursor = b'\x1b[5 q' in buf   # blinking-bar DECSCUSR (insert mode)
if ok and has_cursor:
    print('OK')
else:
    print('FAIL: status=' + str(status) + ' ok=' + str(ok) + ' cursor=' + str(has_cursor))
    print('Output: ' + repr(buf[-200:]))
    sys.exit(1)
"
