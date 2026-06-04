#!/usr/bin/env bash
# Parity: a focused TuiQml Button consumes its activation key (acceptKey),
# so Enter does not bubble to the enclosing container — like the C++ Button.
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
    os.execvp('$BIN', ['$BIN', 'fixtures/tui_qml_consume.qml'])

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
            os.write(master, b'\r')   # Enter -> Button consumes
            time.sleep(0.2)
            os.write(master, b'q')    # quit + dump log
            sent = True
        if b'LOG:' in plain:
            break

signal.signal(signal.SIGALRM, lambda s,f: (os.kill(pid, signal.SIGKILL), sys.exit('FAIL: timeout')))
signal.alarm(5)
try:
    os.kill(pid, signal.SIGKILL); os.waitpid(pid, 0)
except OSError:
    pass
signal.alarm(0)
os.close(master)

plain = buf.decode('utf-8', errors='replace')
if 'CLICK;' in plain and 'VBOX;' not in plain:
    print('OK')
else:
    print('FAIL: consume parity (expected CLICK; without VBOX;)')
    print('Output: ' + repr(plain[-300:]))
    sys.exit(1)
"
