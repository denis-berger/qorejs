#!/usr/bin/env bash
# v0.9: Screen.mouseMode (Explicit/Implicit/None) + hierarchical mouseEnabled.
#   - Implicit: an unmarked Button receives the click.
#   - Implicit + container mouseEnabled:"off": subtree disabled, click falls
#     through to the Screen handler.
#   - None (default): no SGR mouse-tracking enable sequence is emitted.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: 'python3' not available"
    exit 0
fi

python3 -c "
import pty, os, time, select, sys, signal

def run(fixture, click=None):
    pid, master = pty.fork()
    if pid == 0:
        os.execvp('$BIN', ['$BIN', fixture])
    import termios, tty
    try: tty.setraw(master)
    except termios.error: pass
    buf = b''
    time.sleep(0.5)
    # drain initial render
    try:
        while True:
            r,_,_ = select.select([master],[],[],0.05)
            if r: buf += os.read(master, 4096)
            else: break
    except OSError: pass
    if click is not None:
        os.write(master, click)
    else:
        os.write(master, b'\x03')  # Ctrl-C
    signal.signal(signal.SIGALRM, lambda s,f: (os.kill(pid, signal.SIGKILL), sys.exit('FAIL: timeout ' + fixture)))
    signal.alarm(5)
    # The read fails when the program is gone and its output is read. Asking for the
    # exit before that loses output, and the second waitpid has no process.
    while True:
        r,_,_ = select.select([master],[],[],0.1)
        if r:
            try: buf += os.read(master, 4096)
            except OSError: break
    try: _, status = os.waitpid(pid, 0)
    except OSError: status = 0
    signal.alarm(0)
    try: os.close(master)
    except OSError: pass
    return buf.decode('utf-8', errors='replace'), status

# 1. Implicit: unmarked Button clicked.
out,_ = run('fixtures/tui-mouse-mode-implicit.qml', b'\x1b[<0;5;3M')
assert 'IMPLICIT_CLICKED' in out, 'implicit mode: button not clicked: ' + repr(out[:300])

# 2. Hierarchical off: disabled subtree, click falls through to Screen.
out,_ = run('fixtures/tui-mouse-mode-off.qml', b'\x1b[<0;5;3M')
assert 'OFF_OK' in out, 'hierarchical off failed: ' + repr(out[:300])

# 3. None (default): no tracking-enable sequence.
out,_ = run('fixtures/tui-mouse-mode-none.qml')
assert 'NONE_READY' in out, 'none mode: never started: ' + repr(out[:300])
assert '\x1b[?1002h' not in out, 'none mode emitted mouse tracking enable'

print('OK')
"
