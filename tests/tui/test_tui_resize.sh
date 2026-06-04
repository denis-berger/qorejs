#!/usr/bin/env bash
# Milestone 9: SIGWINCH triggers re-layout and emits the resized signal.
# Uses Python to open a real PTY, launch qorejs, resize the PTY, and verify
# Screen.columns/rows update via the resized signal.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! python3 -c "import pty, fcntl, termios, struct, select" 2>/dev/null; then
    echo "SKIP: python3 with pty/fcntl not available"
    exit 0
fi

export TEST_DIR="$(pwd)"

out=$(python3 -u - "$BIN" 2>&1 <<'PYEOF'
import sys, os, pty, fcntl, termios, struct, select, time

bin_path = sys.argv[1]
test_dir = os.environ["TEST_DIR"]
fixture  = os.path.join(test_dir, "fixtures/tui_resize.qml")

pid, master_fd = pty.fork()
if pid == 0:
    # Child: set PTY size before exec so qorejs sees 80x24 from the start.
    ws = struct.pack('HHHH', 24, 80, 0, 0)
    fcntl.ioctl(sys.stdout.fileno(), termios.TIOCSWINSZ, ws)
    os.execvp(bin_path, [bin_path, fixture])
    os._exit(127)

collected = b""
deadline = time.monotonic() + 2.0
while time.monotonic() < deadline:
    r, _, _ = select.select([master_fd], [], [], 0.1)
    if r:
        try:
            collected += os.read(master_fd, 4096)
        except OSError:
            break
    if b"COLS:" in collected and b"ROWS:" in collected:
        break

# Resize PTY — kernel delivers SIGWINCH to the child process group.
ws2 = struct.pack('HHHH', 20, 60, 0, 0)
fcntl.ioctl(master_fd, termios.TIOCSWINSZ, ws2)

deadline = time.monotonic() + 4.0
while time.monotonic() < deadline:
    r, _, _ = select.select([master_fd], [], [], 0.1)
    if r:
        try:
            collected += os.read(master_fd, 4096)
        except OSError:
            break
    if b"RESIZED:" in collected or b"TIMEOUT" in collected:
        break

try:
    os.waitpid(pid, 0)
except ChildProcessError:
    pass
os.close(master_fd)

print(collected.decode("utf-8", errors="replace"))
PYEOF
)

# Strip ANSI escape sequences and carriage returns.
clean=$(printf '%s' "$out" | tr -d '\r' | sed $'s/\x1b\\[[?]*[0-9;]*[a-zA-Z]//g')

# Initial dimensions must match the PTY size set before launch (80x24).
printf '%s\n' "$clean" | grep -q 'COLS:80'        || { echo "FAIL: initial COLS:80 not found"; echo "--- output ---"; printf '%s\n' "$clean"; exit 1; }
printf '%s\n' "$clean" | grep -q 'ROWS:24'        || { echo "FAIL: initial ROWS:24 not found"; echo "--- output ---"; printf '%s\n' "$clean"; exit 1; }

printf '%s\n' "$clean" | grep -q 'RESIZED:60x20'  || { echo "FAIL: RESIZED:60x20 not found"; echo "--- output ---"; printf '%s\n' "$clean"; exit 1; }
printf '%s\n' "$clean" | grep -q 'TIMEOUT'        && { echo "FAIL: timed out waiting for resize"; exit 1; }

echo "OK"
