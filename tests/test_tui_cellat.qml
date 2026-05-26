import QtQml 2.15
import Tui 1.0 as Tui

// Cell introspection tests. No PTY needed.
QtObject {
    function fail(msg) { console.log("FAIL:", msg); exit(1); }
    function ok(cond, msg) { if (!cond) fail(msg); }
    function equal(a, b, msg) { if (a !== b) fail(msg + ": got " + JSON.stringify(a) + " expected " + JSON.stringify(b)); }

    Component.onCompleted: {
        // --- default cell: empty buffer ---
        var c = Tui.Render.cellAt({ cols: 3, rows: 1, col: 0, row: 0 });
        equal(c.ch, 32, "default cell ch is space (32)");
        ok(c.fg === null, "default cell fg is null");
        ok(c.bg === null, "default cell bg is null");
        equal(c.attrs, 0, "default cell attrs is 0");

        // --- text "AB" at (0,0) ---
        c = Tui.Render.cellAt({ cols: 3, rows: 1, col: 0, row: 0,
            puts: [{ col: 0, row: 0, text: "AB" }] });
        equal(c.ch, 65, "A at col 0");

        c = Tui.Render.cellAt({ cols: 3, rows: 1, col: 1, row: 0,
            puts: [{ col: 0, row: 0, text: "AB" }] });
        equal(c.ch, 66, "B at col 1");

        // --- colored cell ---
        c = Tui.Render.cellAt({ cols: 1, rows: 1, col: 0, row: 0,
            puts: [{ col: 0, row: 0, text: "X", fg: 0xff0000, bg: 0x00ff00 }] });
        equal(c.fg, 0xff0000, "fg is red");
        equal(c.bg, 0x00ff00, "bg is green");

        // --- bold attrs ---
        c = Tui.Render.cellAt({ cols: 1, rows: 1, col: 0, row: 0,
            puts: [{ col: 0, row: 0, text: "B", attrs: 1 }] });
        equal(c.attrs, 1, "bold attrs is 1");

        // --- wide char: leader + continuation sentinel ---
        // 日 (U+65E5) is 2 cells wide.
        c = Tui.Render.cellAt({ cols: 5, rows: 1, col: 0, row: 0,
            puts: [{ col: 0, row: 0, text: "日" }] });
        equal(c.ch, 0x65E5, "wide char leader codepoint");

        c = Tui.Render.cellAt({ cols: 5, rows: 1, col: 1, row: 0,
            puts: [{ col: 0, row: 0, text: "日" }] });
        equal(c.ch, 0, "wide char continuation is 0");

        // --- out of bounds returns default cell ---
        c = Tui.Render.cellAt({ cols: 3, rows: 1, col: 99, row: 99 });
        equal(c.ch, 32, "oob cell ch is space");

        console.log("OK: tui cellAt");
        exit(0);
    }
}
