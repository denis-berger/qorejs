#!/usr/bin/env qorejs
// What a terminal sends and what the Screen makes of it (review findings R9-6, R9-10,
// R9-15, R9-21, R9-22, R9-24): the forms of one key that differ between terminals, the
// order of keys and mouse events, a sequence that arrives in pieces, and characters
// beyond U+1000 in the text widgets.
Sys.setenv("QOREJS_TTY", "buffer");

var failed = 0;
function check(what, got, want) {
    if (got === want) return;
    failed++;
    console.error("FAIL: " + what + "\n   got: " + got + "\n  want: " + want);
}

var comp = Qt.createComponent("file://" + __dirname + "/fixtures/key-parser.qml");
if (comp.status === 3) { console.error("FAIL: fixture: " + comp.errorString()); exit(1); }
var ui = comp.createObject(null), got = [];
ui.key.connect(function (name) { got.push(name); });

// "|" is a pause longer than the one that makes an ESC the Escape key, "~~" a short one.
var cases = [
    ["Home and End of tmux, screen, PuTTY", "\x1b[1~\x1b[4~", "Home End"],
    ["Home and End of rxvt", "\x1b[7~\x1b[8~", "Home End"],
    ["Home and End of xterm", "\x1b[H\x1b[F\x1bOH\x1bOF", "Home End Home End"],
    ["F1 to F5 of the Linux console", "\x1b[[A\x1b[[B\x1b[[C\x1b[[D\x1b[[E", "F1 F2 F3 F4 F5"],
    ["F1 to F4 of xterm and rxvt", "\x1bOP\x1bOS\x1b[11~\x1b[14~", "F1 F4 F1 F4"],
    ["F5 to F12", "\x1b[15~\x1b[17~\x1b[21~\x1b[23~\x1b[24~", "F5 F6 F10 F11 F12"],
    ["cursor keys, both modes", "\x1b[A\x1b[D\x1bOA\x1bOD", "Up Left Up Left"],
    ["keypad in application mode", "\x1bOp\x1bOy\x1bOk\x1bOM", "0 9 + Enter"],
    ["modifiers", "\x1b[1;5A\x1b[3;2~\x1b[1;3P", "Ctrl+Up Shift+Delete Alt+F1"],

    ["Alt+Backspace and Alt+Enter", "\x1b\x7f\x1b\r", "Alt+Backspace Alt+Enter"],
    ["Alt with a letter that is not ASCII", "\x1bä", "Alt+ä"],
    ["Alt+O alone, then a key", "\x1bO|x", "Shift+Alt+O x"],
    ["Alt+[ alone, then a key", "\x1b[|x", "Alt+[ x"],
    ["Alt+O and a letter no key has", "\x1bOz", "Shift+Alt+O z"],
    ["Escape alone, then a key", "\x1b|x", "Escape x"],
    ["Ctrl+Space", "\x00", "Ctrl+Space"],
    ["Ctrl with a sign", "\x1c\x1d\x1e\x1f", "Ctrl+\\ Ctrl+] Ctrl+^ Ctrl+_"],

    ["characters of every length", "aä€日😀", "a ä € 日 😀"],
    ["a wrong UTF-8 byte does not take the next key", "\xc3|x", null],

    ["keys and mouse in the order they came", "a\x1b[<0;3;3Mb", "a press0 b"],
    ["the wheel", "\x1b[<64;3;3M\x1b[<65;3;3M", "wheel1 wheel-1"],
    ["the wheel sideways and further buttons are no events", "\x1b[<66;3;3M\x1b[<67;3;3M\x1b[<128;3;3Mx", "x"],
    ["numbers out of range", "\x1b[<0;99999999999999;1M\x1b[99999999999999~x", "press0 x"],
    ["a sequence longer than any there is", "\x1b[" + "1;".repeat(200) + "Ax", "x"],

    ["a sequence in pieces, 30 ms apart", "\x1b~~[~~A", "Up"],
    ["a sequence broken off by the next", "\x1b[1\x1b[A", "Up"],
    ["what came after Ctrl-C", "\x03ab", "Ctrl+C a b"]
];

var i = 0;
function next() {
    if (i === cases.length) return textWidgets();
    var c = cases[i++], pieces = c[1].split(/(\||~~)/);
    got = [];
    (function send() {
        if (pieces.length === 0)
            return setTimeout(function () {
                if (c[2] !== null) check(c[0], got.join(" "), c[2]);
                next();
            }, 70);
        var piece = pieces.shift();
        if (piece === "|") return setTimeout(send, 90);
        if (piece === "~~") return setTimeout(send, 30);
        ui.ttySendInput(piece);
        send();
    })();
}

function textWidgets() {
    var S = "\x1b[D", DEL = "\x7f";
    ui.texts = true;
    ui.grantInitialFocus();
    ui.ttySendInput("a€日😀ä");
    check("typed into Input", ui.inputText, "a€日😀ä");
    ui.ttySendInput(S + DEL);                                  // the emoji before the last
    check("Backspace removes a whole emoji", ui.inputText, "a€日ä");
    ui.ttySendInput("😀" + S + "x");
    check("Left goes over a whole emoji", ui.inputText, "a€日x😀ä");
    ui.ttySendInput("\x1b[3~");
    check("Delete removes a whole emoji", ui.inputText, "a€日xä");
    ui.ttySendInput("\x1b[F one two\x1b\x7f");
    check("Alt+Backspace removes a word", ui.inputText, "a€日xä one ");

    ui.ttySendInput("\ta€日😀ä" + S + S + "x\x1b[C" + DEL);
    check("typed into TextEdit", ui.editText, "a€日xä");
    exit(failed ? 1 : 0);
}

setTimeout(next, 50);
setTimeout(function () { console.error("FAIL: timed out"); exit(1); }, 15000);
