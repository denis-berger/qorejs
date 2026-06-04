#!/bin/bash
# Test Repeater: delegates appear between Header and Footer, Down changes selection.
set -e
cd "$(dirname "$0")"

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: 'python3' not available"
    exit 0
fi

python3 - <<'PYEOF'
import os, pty, select, time, struct, fcntl, termios, signal, sys, re

BINARY = os.environ.get("QOREJS_BIN", "../../build/qorejs")
QML = "fixtures/tui_repeater.qml"

def set_pty_size(fd):
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 24, 80, 0, 0))

def read_all(fd, timeout=1.0):
    buf = b""
    end = time.time() + timeout
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], min(0.1, max(0, end - time.time())))
        if r:
            try:
                chunk = os.read(fd, 4096)
                if not chunk: break
                buf += chunk
            except OSError: break
        else: break
    return buf

def extract_lines(raw):
    text = raw.decode("utf-8", errors="replace")
    lines = [[" "] * 80 for _ in range(24)]
    row, col = 0, 0
    i = 0
    while i < len(text):
        c = text[i]
        if c == '\x1b' and i + 1 < len(text) and text[i+1] == '[':
            j = i + 2
            params = ""
            while j < len(text) and text[j] in '0123456789;?':
                params += text[j]; j += 1
            if j < len(text):
                final = text[j]
                if final in ('H', 'f'):
                    parts = params.split(';') if params else ['1','1']
                    row = int(parts[0]) - 1 if parts[0] else 0
                    col = int(parts[1]) - 1 if parts[1] else 0
                i = j + 1; continue
            i = j; continue
        elif c == '\x1b':
            i += 2; continue
        elif c >= ' ':
            if 0 <= row < 24 and 0 <= col < 80:
                lines[row][col] = c; col += 1
            i += 1; continue
        elif c == '\n':
            row += 1; col = 0; i += 1; continue
        elif c == '\r':
            col = 0; i += 1; continue
        else:
            i += 1; continue
        i += 1
    return ["".join(r).rstrip() for r in lines if "".join(r).strip()]

pid, fd = pty.fork()
if pid == 0:
    os.execv(BINARY, [BINARY, QML]); os._exit(1)

set_pty_size(fd)
buf = b""
end = time.time() + 3
while time.time() < end:
    r, _, _ = select.select([fd], [], [], 0.5)
    if r:
        try:
            chunk = os.read(fd, 4096)
            if not chunk: break
            buf += chunk
            if b"READY" in buf: break
        except OSError: break

time.sleep(0.5)
buf += read_all(fd, 0.5)
lines = extract_lines(buf)

# Check initial layout
ok = True
errors = []

def check(label, cond):
    global ok
    if not cond:
        errors.append(label)
        ok = False

# Header should be first visible line
header_found = any("Header" in l for l in lines)
check("Header present", header_found)

# Footer should be AFTER delegates
delegate_lines = [l for l in lines if "item" in l]
check("3 delegates present", len(delegate_lines) == 3)

footer_lines = [l for l in lines if "Footer" in l]
check("Footer present", len(footer_lines) == 1)

# Verify order: Header before delegates before Footer
header_idx = next((i for i, l in enumerate(lines) if "Header" in l), -1)
first_delegate_idx = next((i for i, l in enumerate(lines) if "item" in l), -1)
footer_idx = next((i for i, l in enumerate(lines) if "Footer" in l), -1)
check("Header < delegates < Footer order", header_idx < first_delegate_idx < footer_idx)

# First delegate should be selected (has "> ")
first_delegate = next((l for l in lines if "item 0" in l), "")
check("First delegate selected", "> " in first_delegate)

# Send Down arrow to change selection
os.write(fd, b"\x1b[B")
time.sleep(0.3)
buf += read_all(fd, 0.5)
lines2 = extract_lines(buf)

# Second delegate should now be selected
second_delegate = next((l for l in lines2 if "item 1" in l), "")
check("Second delegate selected after Down", "> " in second_delegate)

# Send Enter to exit
os.write(fd, b"\x0d")
time.sleep(0.3)

try: os.kill(pid, signal.SIGTERM)
except OSError: pass
try: os.close(fd)
except OSError: pass
try:
    _, st = os.waitpid(pid, os.WNOHANG)
    ec = os.WEXITSTATUS(st) if os.WIFEXITED(st) else -1
except ChildProcessError:
    ec = 0

check("Exit code 0", ec == 0)

if ok:
    print("OK: Repeater delegates positioned and interactive")
else:
    print(f"FAIL: {', '.join(errors)}")
    for l in lines:
        if l.strip(): print(f"  |{l}|")
    sys.exit(1)
PYEOF
