#!/usr/bin/env bash
# Test Shift-Tab navigates focus backward through items.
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
    os.execvp('$BIN', ['$BIN', 'fixtures/tui_shift_tab.qml'])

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
            # Tab forward: A -> B
            os.write(master, b'\t')
            time.sleep(0.1)
            # Tab forward: B -> C
            os.write(master, b'\t')
            time.sleep(0.1)
            # Shift-Tab backward: C -> B
            os.write(master, b'\x1b[Z')
            time.sleep(0.1)
            # Enter to exit + print log
            os.write(master, b'\r')
            sent = True

# Drain remaining output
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

# Verify the focus log shows B got refocused after Shift-Tab
plain = buf.decode('utf-8', errors='replace')
# After Tab,Tab,Shift-Tab: focus should end on B
# The log tracks activeFocus changes; last focus-gain should be B
if 'B:1' in plain:
    print('OK')
else:
    print('FAIL: Shift-Tab did not return focus to B')
    print('Output: ' + repr(plain[-300:]))
    sys.exit(1)
"
