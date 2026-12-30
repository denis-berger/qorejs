"""A program on a terminal of its own, for the tests that source pty.sh."""
import atexit, fcntl, os, pty, re, select, signal, struct, sys, termios, time

QOREJS = os.environ["QOREJS_BIN"]
UP, DOWN, RIGHT, LEFT = b"\x1b[A", b"\x1b[B", b"\x1b[C", b"\x1b[D"
ENTER, TAB, ESCAPE, CTRL_C, CTRL_D = b"\r", b"\t", b"\x1b", b"\x03", b"\x04"


def click(column, row):
    """The left button goes down on a cell, counted from 1."""
    return b"\x1b[<0;%d;%dM" % (column, row)


class Program:
    """Every wait has an end: a program that does not do what is expected fails the test."""

    def __init__(self, *args, ready="READY", size=(80, 24)):
        """Starts qorejs and waits for the text `ready`, unless that is None."""
        self.raw = b""          # all it wrote
        self.found = 0          # where in `text` the last wait() ended
        self.code = None
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.environ["TERM"] = "xterm"
            self.fd = 0
            self.resize(*size)
            os.execv(QOREJS, [QOREJS, *args])
        atexit.register(self.kill)
        if ready:
            self.wait(ready, 20)
            self.quiet(0.3)     # the first frame may come after the text

    @property
    def text(self):
        """What it wrote, without the escape sequences."""
        return re.sub(r"\x1b\[[0-?]*[ -/]*[@-~]|\r", "", self.raw.decode("utf-8", "replace"))

    def screen(self, size=(80, 24)):
        """The rows as they are on the terminal now. Knows what a Screen writes, not more."""
        rows = [[" "] * size[0] for _ in range(size[1])]
        row = column = 0
        for at, char in re.findall(r"\x1b\[([\d;]*)H|\x1b\[[0-?]*[ -/]*[@-~]|([^\x1b])",
                                   self.raw.decode("utf-8", "replace")):
            if at:
                row, column = (int(n) - 1 for n in at.split(";"))
            elif char == "\n":
                row, column = row + 1, 0
            elif char >= " " and row < size[1] and column < size[0]:
                rows[row][column] = char
                column += 1
        return ["".join(row).rstrip() for row in rows]

    def resize(self, columns, rows):
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, columns, 0, 0))

    def read(self, seconds):
        """Reads what comes next. False: nothing came, None: it is gone."""
        if not select.select([self.fd], [], [], seconds)[0]:
            return False
        try:
            self.raw += os.read(self.fd, 65536)
            return True
        except OSError:
            return None

    def quiet(self, seconds):
        """Reads until nothing comes for so long, at most 3 s: some screens never rest."""
        end = time.monotonic() + 3
        while time.monotonic() < end and self.read(seconds):
            pass

    def wait(self, text, seconds=10):
        """Reads until `text`, a string or a compiled pattern, is there after the last one found."""
        pattern = text if isinstance(text, re.Pattern) else re.compile(re.escape(text))
        end = time.monotonic() + seconds
        while not (match := pattern.search(self.text, self.found)):
            self.check(time.monotonic() < end and self.read(0.1) is not None,
                       "no %r" % pattern.pattern)
        self.found = match.end()
        return match

    def send(self, *keys, pause=0.1):
        """Types one after the other, each when nothing came for `pause` seconds."""
        for key in keys:
            self.quiet(pause)
            os.write(self.fd, key)

    def finish(self, *texts, seconds=10):
        """Waits for the end: exit code 0, and all of `texts` in what it wrote."""
        end = time.monotonic() + seconds
        # Until the read fails: to ask for the exit first loses output.
        while time.monotonic() < end and self.read(0.1) is not None:
            pass
        while not self.ended():
            self.check(time.monotonic() < end, "does not end")
            time.sleep(0.02)
        self.check(self.code == 0, "exit code %s" % self.code)
        for text in texts:
            self.check(text in self.text, "no %r" % text)

    def ended(self):
        if self.code is None:
            pid, status = os.waitpid(self.pid, os.WNOHANG)
            if pid:
                self.code = os.waitstatus_to_exitcode(status)
        return self.code is not None

    def kill(self, sig=signal.SIGKILL):
        if not self.ended():
            os.kill(self.pid, sig)
            self.code = os.waitstatus_to_exitcode(os.waitpid(self.pid, 0)[1])

    def check(self, ok, what):
        if not ok:
            print("FAIL: %s\n--- the end of its output ---\n%s" % (what, self.text[-2000:]))
            sys.exit(1)
