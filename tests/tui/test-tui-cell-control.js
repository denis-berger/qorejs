#!/usr/bin/env qorejs
// A control character in a cell must not reach the terminal of the user (review
// finding R9-3). A device stream could put one there: an overlong UTF-8 form of
// ESC, or a C1 control, both of which the emulator of the Terminal widget took for
// text. What followed was then an escape sequence of the device's choice, for
// example one that writes the clipboard.
Sys.setenv("QOREJS_TTY", "buffer");

var failed = 0;
function check(what, ok, got) {
    if (ok) return;
    failed++;
    console.error("FAIL: " + what + ": " + JSON.stringify(got));
}
function bytes(a) { return new Uint8Array(a).buffer; }

var comp = Qt.createComponent("file://" + __dirname + "/fixtures/terminal-vt.qml");
if (comp.status === 3) { console.error("FAIL: fixture: " + comp.errorString()); exit(1); }
var ui = comp.createObject(null), term = ui.vt;

setTimeout(function () {
    var before = ui.ttyCapturedOutput().length;
    term.write(bytes([0x41, 0xC0, 0x9B, 0x5D, 0x35, 0x32, 0x3B, 0x63, 0x07]));    // "A", ESC in two bytes, "]52;c"
    term.write(bytes([0x0A, 0xE0, 0x80, 0x9B, 0x5B, 0x36, 0x6E]));                // ESC in three bytes, "[6n"
    term.write(bytes([0x0A, 0xC2, 0x9B, 0x33, 0x31, 0x6D, 0xC2, 0x9D]));          // CSI and OSC as C1
    term.write(bytes([0x0A, 0xF7, 0xBF, 0xBF, 0xBF, 0xED, 0xA0, 0x80, 0x5A]));    // no code point at all, a surrogate
    setTimeout(function () {
        var out = ui.ttyCapturedOutput().slice(before);
        // What the renderer itself sends: moving the cursor, colors, the cursor's shape and state.
        var rest = out.replace(/\x1b\[[0-9;?]*[Hmhlq ]q?/g, "");
        check("nothing was drawn", rest.indexOf("A") >= 0 && rest.indexOf("Z") >= 0, rest);
        check("a control character is in the output", !/[\x00-\x1f\x7f-\x9f]/.test(rest), rest);
        exit(failed ? 1 : 0);
    }, 50);
}, 100);
setTimeout(function () { console.error("FAIL: timed out"); exit(1); }, 5000);
