#!/usr/bin/env qorejs
// Headless unit cover for the Terminal widget + VtParser (QOREJS_TTY=buffer):
// feeds known byte sequences to a Terminal and asserts the rendered cells via
// cellAt(), then drives the host tty to prove keystrokes re-encode and forward
// through inputReceived — including Ctrl-C with interceptCtrlC off. No device,
// no openocd, no hardware.
Sys.setenv("QOREJS_TTY", "buffer");

// The fixture (a Screen) owns the Terminal; rtt-tui.qml would muteChain under a
// fullscreen viewer, but this one does not — still, route the verdict through a
// QFile so it is independent of any future console handling.
function say(m) {
    var f = new QFile("/dev/stdout");
    f.open(QIODevice.WriteOnly);
    f.write(m + "\n");
    f.close();
}
function fail(m) { say("FAIL: " + m); exit(1); }
function eq(a, b) { return a === b; }

// A QByteArray signal argument crosses to JS as a UTF-8-decoded string (which is
// why JsRttChannel::write checks isString() first), so accumulate it verbatim.
var comp = Qt.createComponent("file://" + __dirname + "/fixtures/terminal-vt.qml");
if (comp.status === 3) fail("fixture: " + comp.errorString());
var ui = comp.createObject(null);
if (ui === null) fail("could not instantiate fixture");
var term = ui.vt;

var sent = "";
term.inputReceived.connect(function (b) { sent += b; });

var RED = 0xCD0000;       // SGR 31 -> kAnsi16[1]
var TC = 0x010203;        // 38;2;1;2;3
var I256 = 0xFF0000;      // 38;5;196 -> 6x6x6 cube
var ATTR_BOLD = 1;

setTimeout(function () {
    ui.grantInitialFocus();

    // --- SGR colour (16, truecolor, 256) ------------------------------------
    term.write("\x1bc\x1b[31mR\x1b[0m");
    var c = term.cellAt(0, 0);
    if (c.ch !== "R".charCodeAt(0)) fail("red ch=" + c.ch);
    if (c.fg !== RED) fail("red fg=0x" + c.fg.toString(16) + " want 0xcd0000");

    term.write("\x1bc\x1b[38;2;1;2;3mT");
    c = term.cellAt(0, 0);
    if (c.fg !== TC) fail("truecolor fg=0x" + c.fg.toString(16) + " want 0x010203");

    term.write("\x1bc\x1b[38;5;196mN");
    c = term.cellAt(0, 0);
    if (c.fg !== I256) fail("256 fg=0x" + c.fg.toString(16) + " want 0xff0000");

    // --- attributes ---------------------------------------------------------
    term.write("\x1bc\x1b[1mB");
    c = term.cellAt(0, 0);
    if ((c.attrs & ATTR_BOLD) === 0) fail("bold attr not set, attrs=" + c.attrs);

    // --- CR overwrites the line --------------------------------------------
    term.write("\x1bcab\rcd");
    if (term.cellAt(0, 0).ch !== "c".charCodeAt(0)) fail("CR: cell0=" + term.cellAt(0, 0).ch);
    if (term.cellAt(1, 0).ch !== "d".charCodeAt(0)) fail("CR: cell1=" + term.cellAt(1, 0).ch);

    // --- autowrap across the 80-col edge -----------------------------------
    var wide = "";
    for (var i = 0; i < 82; i++) wide += "x";
    term.write("\x1bc" + wide);
    if (term.cellAt(0, 1).ch !== "x".charCodeAt(0))
        fail("autowrap: row1col0=" + term.cellAt(0, 1).ch);

    // --- scrollback grows on overflow --------------------------------------
    term.write("\x1bc");
    for (var j = 0; j < 30; j++) term.write("L\n");
    if (term.scrollbackRows() <= 0)
        fail("scrollback did not grow: " + term.scrollbackRows());

    // --- SU scrolls n DISTINCT rows into history ---------------------------
    // A naive scrollUp pushes the TOP row n times (right count, wrong content);
    // at n=1 — the LF path above — that is invisible, so drive the multi-row
    // form and assert on what paging back actually shows.
    term.write("\x1bc");
    term.write("A\r\nB\r\nC\r\nD");     // rows 0..3
    var before = term.scrollbackRows();
    term.write("\x1b[3S");              // scroll 3 rows off the top
    if (term.scrollbackRows() !== before + 3)
        fail("SU: scrollback grew by " + (term.scrollbackRows() - before) + ", want 3");
    // Page back by 3: the top three visible rows must be A, B, C — not A, A, A.
    var r0 = term.rowText(0, 3), r1 = term.rowText(1, 3), r2 = term.rowText(2, 3);
    if (r0 !== "A" || r1 !== "B" || r2 !== "C")
        fail("SU pushed non-distinct rows: " + JSON.stringify([r0, r1, r2])
             + " want [\"A\",\"B\",\"C\"]");

    // --- newline mode (LF = CR+LF, no staircase) ---------------------------
    term.write("\x1bcfoo\nbar");
    if (term.cellAt(0, 1).ch !== "b".charCodeAt(0))
        fail("LF-newline: row1col0=" + term.cellAt(0, 1).ch + " (staircase?)");

    // --- key passthrough: host tty -> KeyParser -> Terminal -> inputReceived
    term.write("\x1bc");
    sent = "";
    ui.ttySendInput("a");
    ui.ttySendInput("\r");          // Enter -> newline ("\r")
    ui.ttySendInput("\x7f");        // Backspace -> DEL
    ui.ttySendInput("\x1b[A");      // Up arrow
    ui.ttySendInput("\x03");        // Ctrl-C (interceptCtrlC off -> forwarded)
    var expected = "a\r\x7f\x1b[A\x03";
    if (sent !== expected)
        fail("key passthrough sent " + JSON.stringify(sent) + " want " + JSON.stringify(expected));

    say("TERMINAL-VT-OK");
    exit(0);
}, 60);

setTimeout(function () { fail("timed out"); }, 8000);
