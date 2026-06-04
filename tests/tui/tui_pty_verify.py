#!/usr/bin/env python3
"""PTY-based TUI example verification tool.

Runs a TUI QML example in a pseudo-terminal, sends keystrokes, and
parses the ANSI output back into visible text lines for assertion.

Usage:
    python3 tests/tui_pty_verify.py                     # verify all examples
    python3 tests/tui_pty_verify.py examples/tui-menu.qml  # verify one

Requires: qorejs already built at ./build/qorejs
"""

import os, sys, pty, select, time, struct, fcntl, termios, signal

BINARY = os.path.join(os.path.dirname(__file__), "..", "build", "qorejs")
ROWS, COLS = 24, 80


def set_pty_size(fd, rows=ROWS, cols=COLS):
    winsize = struct.pack("HHHH", rows, cols, 0, 0)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, winsize)


def read_all(fd, timeout=1.0):
    """Read everything available from fd within timeout."""
    buf = b""
    end = time.time() + timeout
    while time.time() < end:
        remaining = max(0, end - time.time())
        r, _, _ = select.select([fd], [], [], min(0.1, remaining))
        if r:
            try:
                chunk = os.read(fd, 4096)
                if not chunk:
                    break
                buf += chunk
            except OSError:
                break
        else:
            break
    return buf


def extract_visible_lines(raw_bytes, rows=ROWS, cols=COLS):
    """Parse ANSI cursor-positioning output into visible text lines."""
    text = raw_bytes.decode("utf-8", errors="replace")
    lines = [[" "] * cols for _ in range(rows)]
    cursor_row, cursor_col = 0, 0

    i = 0
    while i < len(text):
        c = text[i]
        if c == '\x1b' and i + 1 < len(text) and text[i + 1] == '[':
            # CSI sequence
            j = i + 2
            params = ""
            while j < len(text) and text[j] in '0123456789;?':
                params += text[j]
                j += 1
            if j < len(text):
                final = text[j]
                if final in ('H', 'f'):
                    parts = params.split(';') if params else ['1', '1']
                    if len(parts) >= 2:
                        cursor_row = int(parts[0]) - 1 if parts[0] else 0
                        cursor_col = int(parts[1]) - 1 if parts[1] else 0
                # Skip all other CSI sequences (K, J, m, h, l, etc.)
                i = j + 1
                continue
            i = j
            continue
        elif c == '\x1b' and i + 1 < len(text) and text[i + 1] == ']':
            # OSC sequence
            j = text.find('\x07', i)
            if j == -1:
                j = text.find('\x1b\\', i)
                if j == -1:
                    break
                i = j + 2
            else:
                i = j + 1
            continue
        elif c == '\x1b':
            i += 2
            continue
        elif c == '\n':
            cursor_row += 1
            cursor_col = 0
            i += 1
            continue
        elif c == '\r':
            cursor_col = 0
            i += 1
            continue
        elif c >= ' ':
            if 0 <= cursor_row < rows and 0 <= cursor_col < cols:
                lines[cursor_row][cursor_col] = c
                cursor_col += 1
            i += 1
            continue
        else:
            i += 1
            continue
        i += 1

    return ["".join(row).rstrip() for row in lines if "".join(row).strip()]


def run_tui(qml_path, keys=None, exit_key=b"q", ready_timeout=3):
    """Run a TUI example, send keys, return structured results.

    keys: list of (bytes, label) tuples to send
    Returns dict with 'initial', 'final', 'key_results', 'exit_code'.
    """
    if keys is None:
        keys = []

    pid, fd = pty.fork()
    if pid == 0:
        os.execv(BINARY, [BINARY, qml_path])
        os._exit(1)

    set_pty_size(fd)

    # Wait for READY marker or initial render
    all_output = b""
    deadline = time.time() + ready_timeout
    while time.time() < deadline:
        r, _, _ = select.select([fd], [], [], 0.5)
        if r:
            try:
                chunk = os.read(fd, 4096)
                if not chunk:
                    break
                all_output += chunk
                if b"READY" in all_output:
                    break
            except OSError:
                break

    # Wait for render to complete
    time.sleep(0.5)
    all_output += read_all(fd, 0.5)
    initial_lines = extract_visible_lines(all_output)

    # Send keys one at a time
    key_results = []
    for key_bytes, label in keys:
        try:
            os.write(fd, key_bytes)
        except OSError:
            break
        time.sleep(0.3)
        resp = read_all(fd, 0.5)
        all_output += resp
        resp_lines = extract_visible_lines(resp)
        key_results.append((label, resp_lines))

    # Final render capture
    time.sleep(0.2)
    all_output += read_all(fd, 0.5)
    final_lines = extract_visible_lines(all_output)

    # Send exit key
    try:
        os.write(fd, exit_key)
    except OSError:
        pass
    time.sleep(0.3)
    all_output += read_all(fd, 1.0)

    # Cleanup
    try:
        os.kill(pid, signal.SIGTERM)
    except OSError:
        pass
    time.sleep(0.1)
    try:
        os.close(fd)
    except OSError:
        pass
    try:
        _, status = os.waitpid(pid, os.WNOHANG)
        exit_code = os.WEXITSTATUS(status) if os.WIFEXITED(status) else -1
    except ChildProcessError:
        exit_code = 0

    return {
        "initial": initial_lines,
        "final": final_lines,
        "key_results": key_results,
        "exit_code": exit_code,
    }


def verify_all():
    """Run built-in verification of all TUI examples."""
    examples_dir = os.path.join(os.path.dirname(__file__), "..", "examples")
    passed = 0
    failed = 0

    tests = [
        ("tui-keyecho.qml", [
            (b"a", "press 'a'"),
            (b"\x1b[A", "Up arrow"),
            (b"\x1b[1;5A", "Ctrl+Up"),
        ], b"q", [
            lambda r: r["exit_code"] == 0,
            lambda r: any("Key Echo" in l for l in r["initial"]),
            lambda r: any("'a'" in l for _, lines in r["key_results"] for l in lines),
            lambda r: any("Up" in l for _, lines in r["key_results"] for l in lines),
            lambda r: any("Ctrl" in l for _, lines in r["key_results"] for l in lines),
        ]),
        ("tui-focus.qml", [
            (b"\t", "Tab"),
            (b"\t", "Tab again"),
            (b"\x1b[Z", "Shift-Tab"),
        ], b"q", [
            lambda r: r["exit_code"] == 0,
            lambda r: any("Focus Demo" in l for l in r["initial"]),
            lambda r: any("> First" in l for l in r["initial"]),
            lambda r: any("> Second" in l for _, lines in r["key_results"] for l in lines),
            lambda r: any("> Third" in l for _, lines in r["key_results"] for l in lines),
        ]),
        ("tui-menu.qml", [
            (b"\x1b[B", "Down"),
            (b"\x1b[B", "Down again"),
            (b"\x1b[A", "Up"),
        ], b"\x0d", [
            lambda r: r["exit_code"] == 0,
            lambda r: any("Menu" in l for l in r["initial"]),
            lambda r: any("> Show system info" in l for l in r["initial"]),
            lambda r: any("> List directory" in l for _, lines in r["key_results"] for l in lines),
            lambda r: any("> Check network" in l for _, lines in r["key_results"] for l in lines),
        ]),
    ]

    print("=" * 60)
    print("TUI Example Verification")
    print("=" * 60)

    for name, keys, exit_key, assertions in tests:
        print(f"\n--- {name} ---")
        qml_path = os.path.join(examples_dir, name)
        r = run_tui(qml_path, keys, exit_key)

        for i, check in enumerate(assertions):
            ok = check(r)
            sym = "PASS" if ok else "FAIL"
            print(f"  [{sym}] assertion {i + 1}")
            if ok:
                passed += 1
            else:
                failed += 1

        print(f"  Exit code: {r['exit_code']}")
        if failed > 0 or True:
            print("  Initial render:")
            for line in r["initial"]:
                print(f"    |{line}|")

    print(f"\n{'=' * 60}")
    print(f"Results: {passed} passed, {failed} failed")
    return failed == 0


if __name__ == "__main__":
    if len(sys.argv) > 1:
        # Single example mode
        path = sys.argv[1]
        print(f"Running: {path}")
        r = run_tui(path)
        print(f"Exit code: {r['exit_code']}")
        print("Rendered lines:")
        for line in r["final"]:
            print(f"  |{line}|")
    else:
        ok = verify_all()
        sys.exit(0 if ok else 1)
