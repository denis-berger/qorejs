#!/usr/bin/env bash
# A Screen on a real terminal (review findings R9-5, R9-7, R9-8, R9-9):
#   - the script's own signal handler stays, a signal that is ignored stays ignored,
#     and one that ends the process still restores the terminal
#   - the end of stdin does not make the process spin
#   - a frame that a signal interrupts, or that a non-blocking terminal does not take
#     at once, arrives whole
#   - a system without locale files shows more than ASCII
set -u
cd "$(dirname "$0")"
export BIN="${QOREJS_BIN:-../../build/qorejs}"

if ! command -v python3 >/dev/null 2>&1; then
    echo "SKIP: 'python3' not available"
    exit 0
fi

exec python3 - <<'PY'
import fcntl, os, pty, re, select, signal, struct, subprocess, sys, tempfile, termios, threading, time

BIN = os.environ["BIN"]
failed = []

def check(what, ok, got=""):
    if not ok:
        failed.append(what)
        print("FAIL:", what, got)

def spawn(args, setup=""):
    """Starts args on a terminal of 60 rows by 200 columns, after the shell code `setup`."""
    master, slave = pty.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", 60, 200, 0, 0))
    p = subprocess.Popen(["setsid", "-c", "sh", "-c", setup + 'exec "$@"', "sh"] + args,
                         stdin=slave, stdout=slave, stderr=subprocess.DEVNULL)
    os.close(slave)
    return p, master

def read(fd, secs, until=None, size=65536, pause=0, each=None):
    out, end = b"", time.time() + secs
    while time.time() < end and not (until and until in out):
        if each:
            each()
        if select.select([fd], [], [], 0.05)[0]:
            try:
                out += os.read(fd, size)
            except OSError:
                break
            time.sleep(pause)
    return out

def ended(p, secs=3):
    try:
        return p.wait(secs)
    except subprocess.TimeoutExpired:
        return None

def stop(p, fd):
    if p.poll() is None:
        p.kill()
    p.wait()
    os.close(fd)

def own_handler():
    with tempfile.TemporaryDirectory() as d:
        note = os.path.join(d, "note")
        p, fd = spawn([BIN, "fixtures/tty-signal.js", note])
        read(fd, 5, b"READY")
        read(fd, 0.2)
        p.send_signal(signal.SIGTERM)
        code = ended(p)
        check("the script's handler runs and its exit code counts",
              code == 3 and os.path.exists(note), "exit %s" % code)
        stop(p, fd)

def default_and_ignored():
    p, fd = spawn([BIN, "fixtures/tui-utf8.qml"], "trap '' HUP; ")
    read(fd, 5, b"READY")
    read(fd, 0.2)
    p.send_signal(signal.SIGHUP)
    code = ended(p, 0.5)
    check("an ignored SIGHUP stays ignored", code is None, "exit %s" % code)
    p.send_signal(signal.SIGTERM)
    out = read(fd, 3)
    code = ended(p)
    check("SIGTERM ends the process", code == -signal.SIGTERM, "exit %s" % code)
    check("and the terminal is restored", b"\x1b[?1049l" in out, out[-80:])
    stop(p, fd)

def ticks(p):
    fields = open("/proc/%d/stat" % p.pid).read().rsplit(")", 1)[1].split()
    return int(fields[11]) + int(fields[12])

def end_of_stdin():
    p, fd = spawn([BIN, "fixtures/tui-utf8.qml"], "exec </dev/null; ")
    read(fd, 5, b"READY")
    read(fd, 0.3)
    before = ticks(p)
    read(fd, 1.5)
    used = ticks(p) - before
    check("the end of stdin costs no CPU", p.poll() is None and used < 30, "%d ticks in 1.5 s" % used)
    stop(p, fd)

def whole_frames(what, setup, each=None):
    p, fd = spawn([BIN, "fixtures/tty-frames.qml"], setup)
    first = read(fd, 5, b"A")
    # A slow terminal: the buffer between the two is full all the time.
    out = first + read(fd, 3.5, b"J" * 200, 2048, 0.001, lambda: each and each(p))
    out += read(fd, 1.0, None, 2048, 0.0005, lambda: each and each(p))
    text = re.sub(rb"\x1b\[[0-9;?]*[ -/]*[@-~]", b"", out)
    counts = {chr(c): text.count(bytes([c])) for c in range(65, 75) if bytes([c]) in text}
    check("frames arrive whole: " + what,
          "J" in counts and all(n == 60 * 200 for n in counts.values()), counts)
    stop(p, fd)

def with_signals():
    whole_frames("signals", "", lambda p: p.send_signal(signal.SIGUSR1) if p.poll() is None else None)

def non_blocking():
    code = "import fcntl,os; fcntl.fcntl(1, fcntl.F_SETFL, fcntl.fcntl(1, fcntl.F_GETFL) | os.O_NONBLOCK)"
    whole_frames("non-blocking terminal", "python3 -c '%s'; " % code)

def without_locale():
    hide = ["unshare", "-rm", "sh", "-c", 'mount -t tmpfs none /usr/lib/locale && exec "$@"', "sh"]
    if subprocess.run(hide + ["true"], stderr=subprocess.DEVNULL).returncode != 0:
        print("no mount namespace: the case without locale files is left out")
        return
    p, fd = spawn(hide + [os.path.abspath(BIN), os.path.abspath("fixtures/render-cells.qml")])
    out = read(fd, 5, b"bright")
    check("text without locale files", "Größe 20 °C • ok ─ 👍|end".encode() in out,
          re.sub(rb"\x1b\[[0-9;?]*[ -/]*[@-~]", b"", out)[:200])
    stop(p, fd)

cases = [threading.Thread(target=f) for f in
         (own_handler, default_and_ignored, end_of_stdin, with_signals, non_blocking, without_locale)]
for t in cases: t.start()
for t in cases: t.join()
if failed:
    sys.exit(1)
print("OK")
PY
