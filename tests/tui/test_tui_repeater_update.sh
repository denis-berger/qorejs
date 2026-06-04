#!/usr/bin/env bash
# Test that Repeater correctly updates when model changes at runtime:
# starts with 2 delegates, grows to 4, old delegates are properly removed.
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
    os.execvp('$BIN', ['$BIN', 'fixtures/tui_repeater_update.qml'])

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
            time.sleep(0.5)
            # 'g' grows model from 2 to 4
            os.write(master, b'g')
            time.sleep(0.5)
            # Enter to exit + print inspect
            os.write(master, b'\r')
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
ok = True
errors = []

if not (os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0):
    print('FAIL: exit status ' + str(status))
    print('Output: ' + repr(plain_out[-500:]))
    sys.exit(1)

# Check count is 4
if 'COUNT:4' not in plain_out:
    errors.append('count not 4')
    ok = False

# Check inspect output contains d0..d3 and Header/Footer
for d in ['d0', 'd1', 'd2', 'd3']:
    if d not in plain_out:
        errors.append(d + ' missing from inspect')
        ok = False

if 'Header' not in plain_out:
    errors.append('Header missing')
    ok = False
if 'Footer' not in plain_out:
    errors.append('Footer missing')
    ok = False

if ok:
    print('OK')
else:
    print('FAIL: ' + ', '.join(errors))
    print('Output: ' + repr(plain_out[-500:]))
    sys.exit(1)
"
