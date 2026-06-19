#!/usr/bin/env bash
# Ctrl-C in raw mode should exit cleanly (exit 0).
# The TUI puts the terminal into raw mode where Ctrl-C arrives as byte 0x03
# on stdin instead of generating SIGINT. TuiScreen must read stdin and exit.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: 'python3' not available"
    exit 0
fi

python3 -c "
import pty, os, time, select, sys, re, signal

pid, master = pty.fork()
if pid == 0:
    os.execvp('$BIN', ['$BIN', 'fixtures/tui-ctrlc.qml'])

buf = b''
sent = False
deadline = time.time() + 5
while time.time() < deadline:
    r, _, _ = select.select([master], [], [], 0.2)
    if r:
        try:
            chunk = os.read(master, 4096)
        except OSError:
            break
        buf += chunk
        plain = re.sub(rb'\x1b\[[?]*[0-9;]*[a-zA-Z]', b'', buf)
        if b'CTRLC_READY' in plain and not sent:
            time.sleep(0.3)
            os.write(master, b'\x03')
            sent = True

# Child should have exited by now. Blocking wait (with timeout via alarm).
def alarm_handler(signum, frame):
    os.kill(pid, signal.SIGKILL)
    os.waitpid(pid, 0)
    print('FAIL: timeout')
    sys.exit(1)

signal.signal(signal.SIGALRM, alarm_handler)
signal.alarm(3)
_, status = os.waitpid(pid, 0)
signal.alarm(0)
os.close(master)

if os.WIFEXITED(status) and os.WEXITSTATUS(status) == 0:
    print('OK')
else:
    print('FAIL: unexpected exit status ' + str(status))
    sys.exit(1)
"
