#!/usr/bin/env qorejs
// The emulator of the Terminal widget (review findings R9-16, R9-17, R9-19,
// R9-20): what a shell, a full-screen program and a resize make of its screen.
Sys.setenv("QOREJS_TTY", "buffer");

var failed = 0;
function check(what, got, want) {
    got = JSON.stringify(got), want = JSON.stringify(want);
    if (got === want) return;
    failed++;
    console.error("FAIL: " + what + "\n   got: " + got + "\n  want: " + want);
}

var comp = Qt.createComponent("file://" + __dirname + "/fixtures/terminal-vt.qml");
if (comp.status === 3) { console.error("FAIL: fixture: " + comp.errorString()); exit(1); }
var ui = comp.createObject(null), term = ui.vt;
var sent = "";
term.inputReceived.connect(function (b) { sent += b; });

function fresh(text) { term.write("\x18\x1bc" + text); }
function rows(n) { var r = []; for (var i = 0; i < n; i++) r.push(term.rowText(i, 0)); return r; }
function chars(n) { var r = []; for (var i = 0; i < n; i++) r.push(term.cellAt(i, 0).ch); return r; }

// Resizes the window, then runs `then` when the widget has its new size.
function resize(cols, lines, then) { ui.ttyResize(cols, lines); setTimeout(then, 40); }

function sequences() {
    fresh("\x1b(0lqk\x1b(B|\x1b#8x\x1b%Gy");
    check("a charset designation prints nothing", rows(1), ["lqk|xy"]);
    fresh("a\x1b[4:3mb\x1b[<uc\x1b[>4;2md\x1b[=5he");
    check("colons and private prefixes print nothing", rows(1), ["abcde"]);
    check("ESC[4:3m is an underline only", term.cellAt(1, 0).attrs, 8);
    check("ESC[>4;2m is no underline and dim", term.cellAt(3, 0).attrs, 8);
    fresh("\x1b[4mu\x1b[4:0mn");
    check("ESC[4:0m ends it", term.cellAt(1, 0).attrs, 0);
    fresh("\x1b[?25l\x1b[>25hx");
    fresh("\x1b[;5HX");
    check("the first parameter left out", term.cellAt(4, 0).ch, 88);
    fresh("a\x1b[2\nCb");
    check("a line feed inside a sequence", [rows(1)[0], term.cellAt(2, 1).ch], ["a", 98]);
    fresh("a\x1b[2\x18Cb");
    check("CAN ends a sequence", rows(1), ["aCb"]);
    fresh("a\x1b[5 qb\x1b]0;title\x07c\x1bP1$r0m\x1b\\d");
    check("sequences without a use print nothing", rows(1), ["abcd"]);
    fresh("\x1b[" + "1;".repeat(300) + "mx\x1b[38m\x1b[48;5m\x1b[38;2;1my");
    check("too many and too few parameters", rows(1), ["xy"]);

    fresh("\x1b[38:2::1:2:3ma\x1b[38:2:4:5:6mb\x1b[38:5:196mc\x1b[38;2;7;8;9md\x1b[38;5;999me");
    check("colors in all their forms", [0, 1, 2, 3, 4].map(function (i) { return term.cellAt(i, 0).fg; }),
          [0x010203, 0x040506, 0xff0000, 0x070809, 0x070809]);
    fresh("\x1b[44m\x1b[2J");
    check("the screen is erased in the current color", term.cellAt(5, 3).bg, 0x0000ee);
    fresh("\x1b[41mx\x1b[K\x1b[0m");
    check("so is a line", [term.cellAt(5, 0).bg, term.cellAt(5, 1).bg], [0xcd0000, -1]);
}

function insertAndDelete() {
    function five(more) { fresh("11\r\n22\r\n33\r\n44\r\n55" + more); return rows(6); }
    check("IL", five("\x1b[2;1H\x1b[2Lnew"), ["11", "new", "", "22", "33", "44"]);
    check("DL", five("\x1b[1;1H\x1b[2M"), ["33", "44", "55", "", "", ""]);
    check("SD", five("\x1b[2T"), ["", "", "11", "22", "33", "44"]);
    check("SU", five("\x1b[S"), ["22", "33", "44", "55", "", ""]);
    check("RI in the first row", five("\x1b[1;1H\x1bMx"), ["x", "11", "22", "33", "44", "55"]);
    check("SU between margins", five("\x1b[2;4r\x1b[S"), ["11", "33", "44", "", "55", ""]);
    check("IL between margins", five("\x1b[2;4r\x1b[3;1H\x1b[L"), ["11", "22", "", "33", "55", ""]);
    check("DL below the margins", five("\x1b[2;4r\x1b[5;1H\x1b[M"), ["11", "22", "33", "44", "55", ""]);
    function line(more) { fresh("abcdef" + more); return rows(1)[0]; }
    check("ICH", line("\x1b[1;2H\x1b[2@"), "a  bcdef");
    check("DCH", line("\x1b[1;2H\x1b[2P"), "adef");
    check("ECH", line("\x1b[1;2H\x1b[2X"), "a  def");
    check("huge counts", five("\x1b[1;1H\x1b[99999L\x1b[99999M\x1b[99999@\x1b[99999P\x1b[99999X\x1b[99999Tend"),
          ["end", "", "", "", "", ""]);
}

function characters() {
    fresh("日本x");
    check("a wide character has two cells", chars(5), [0x65e5, 0, 0x672c, 0, 120]);
    fresh("\x1b[1;20H日");
    check("it does not go in the last column", [rows(1)[0].trim(), term.cellAt(0, 1).ch], ["", 0x65e5]);
    fresh("e\u0301x\u200by");
    check("a combining character has none", chars(3), [101, 120, 121]);
    fresh("\u4e00");
    term.write(new Uint8Array([0xe2, 0xc3, 0xa9, 0xf0, 0x9f, 0x41, 0xff, 0x42]).buffer);
    check("wrong UTF-8 does not take what follows", chars(5), [0x4e00, 0, 0xe9, 0x41, 0x42]);
}

function screens() {
    fresh("line1\nline2$ \x1b[?1049h\x1b[3;3H\x1b7zz\x1b8\x1b[?1049lls");
    check("the cursor after a program that saved its own", rows(2), ["line1", "line2$ ls"]);
    fresh("\x1b[2;3r\x1bcA\nB\nC\nD\nE");
    check("a reset takes the margins back", rows(5), ["A", "B", "C", "D", "E"]);
    fresh("shell\x1b[?1049hprogram\x1bcnew");
    check("a reset leaves the alternate screen", rows(1), ["new"]);
    term.write("\x1b[?1049l");
    check("for good", rows(1), ["new"]);
}

function resizes() {
    fresh("1\n2\n3\n4\n5\nprompt");
    resize(20, 3, function () {
        check("a lower window shows the end", rows(3), ["4", "5", "prompt"]);
        check("and keeps the start", term.scrollbackRows(), 3);
        term.write("!");
        check("the cursor stays in its line", rows(3), ["4", "5", "prompt!"]);
        resize(20, 6, function () {
            fresh("1\n2\n3\n4\n5\nshell\x1b[?1049hprogram");
            resize(24, 4, function () {
                check("the program's screen", rows(1), ["program"]);
                term.write("\x1b[?1049l$");
                check("the shell's screen, resized meanwhile", rows(4), ["3", "4", "5", "shell$"]);
                resize(20, 6, keys);
            });
        });
    });
}

function keys() {
    ui.grantInitialFocus();
    ui.ttySendInput("\x00\x1c\x1f\x1bb\x1b\x7f\x1bä€");
    check("keys on their way to the device", sent, "\x00\x1c\x1f\x1bb\x1b\x7f\x1bä€");
    exit(failed ? 1 : 0);
}

ui.interceptCtrlC = false;
setTimeout(function () {
    resize(20, 6, function () { sequences(); insertAndDelete(); characters(); screens(); resizes(); });
}, 50);
setTimeout(function () { console.error("FAIL: timed out"); exit(1); }, 8000);
