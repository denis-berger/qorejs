import QtQml 2.15
import Tui 1.0 as Tui

// Renderer unit tests. Doesn't construct a Screen — runs without a PTY.
QtObject {
    function fail(msg) { console.log("FAIL:", msg); exit(1); }
    function ok(cond, msg) { if (!cond) fail(msg); }
    function contains(haystack, needle, name) {
        ok(haystack.indexOf(needle) !== -1, name + ": " + JSON.stringify(haystack));
    }

    Component.onCompleted: {
        var ESC = "";

        // --- empty buffer: home cursor, spaces, trailing reset ---
        var s = Tui.Render.render({ cols: 3, rows: 1, tier: "mono", puts: [] });
        contains(s, ESC + "[1;1H", "row1 home");
        ok(s.charAt(s.length - 1) === "m", "ends with SGR: " + JSON.stringify(s));
        contains(s, ESC + "[0m", "trailing reset");
        contains(s, "   ", "three spaces");

        // --- simple text ---
        s = Tui.Render.render({ cols: 5, rows: 1, tier: "mono",
                                puts: [{ col: 0, row: 0, text: "hi" }] });
        contains(s, "hi", "text emitted");

        // --- bold + truecolor red fg ---
        s = Tui.Render.render({ cols: 1, rows: 1, tier: "truecolor",
            puts: [{ col: 0, row: 0, text: "X", fg: 0xff0000, attrs: 1 }] });
        contains(s, ESC + "[0;1;38;2;255;0;0m", "bold truecolor red SGR");

        // --- truecolor bg ---
        s = Tui.Render.render({ cols: 1, rows: 1, tier: "truecolor",
            puts: [{ col: 0, row: 0, text: "X", bg: 0x112233 }] });
        contains(s, "48;2;17;34;51", "truecolor bg params");

        // --- ansi256 red ---
        s = Tui.Render.render({ cols: 1, rows: 1, tier: "256",
            puts: [{ col: 0, row: 0, text: "X", fg: 0xff0000 }] });
        contains(s, "38;5;196", "ansi256 red index");

        // --- ansi16 bright red ---
        s = Tui.Render.render({ cols: 1, rows: 1, tier: "16",
            puts: [{ col: 0, row: 0, text: "X", fg: 0xff0000 }] });
        contains(s, ";91m", "ansi16 bright red SGR");

        // --- mono drops color, keeps bold ---
        s = Tui.Render.render({ cols: 1, rows: 1, tier: "mono",
            puts: [{ col: 0, row: 0, text: "X", fg: 0xff0000, attrs: 1 }] });
        ok(s.indexOf("38;2") === -1 && s.indexOf("38;5") === -1, "mono drops color");
        contains(s, ESC + "[0;1m", "mono keeps bold");

        // --- coalesce same-style runs across non-adjacent puts ---
        s = Tui.Render.render({ cols: 5, rows: 1, tier: "truecolor",
            puts: [
                { col: 0, row: 0, text: "ab", fg: 0xff0000 },
                { col: 2, row: 0, text: "cd", fg: 0xff0000 },
            ]});
        var m = s.match(/\[0;38;2;255;0;0m/g);
        ok(m && m.length === 1, "single SGR for run: matches=" + (m ? m.length : 0));
        contains(s, "abcd", "concatenated text");

        // --- style transitions emit new SGR ---
        s = Tui.Render.render({ cols: 4, rows: 1, tier: "truecolor",
            puts: [
                { col: 0, row: 0, text: "ab", fg: 0xff0000 },
                { col: 2, row: 0, text: "cd", fg: 0x00ff00 },
            ]});
        contains(s, "38;2;255;0;0", "red SGR");
        contains(s, "38;2;0;255;0", "green SGR");

        // --- multi-row: cursor home at each row ---
        s = Tui.Render.render({ cols: 2, rows: 3, tier: "mono",
            puts: [{ col: 0, row: 1, text: "X" }] });
        contains(s, ESC + "[1;1H", "row1 home");
        contains(s, ESC + "[2;1H", "row2 home");
        contains(s, ESC + "[3;1H", "row3 home");

        // --- truncation: text wider than column count is clipped ---
        s = Tui.Render.render({ cols: 3, rows: 1, tier: "mono",
            puts: [{ col: 0, row: 0, text: "abcdefg" }] });
        ok(s.indexOf("abc") !== -1 && s.indexOf("d") === -1,
           "truncation at right edge");

        // --- 256-color: near-white grey r=248 must not produce index 256 ---
        // quantize256(248,248,248) computed 232+(248-8)/10=256 before the fix.
        s = Tui.Render.render({ cols: 1, rows: 1, tier: "256",
            puts: [{ col: 0, row: 0, text: "X", fg: 0xF8F8F8 }] });
        ok(s.indexOf("38;5;256") === -1,
           "quantize256 r=248 must not emit out-of-range index 256: " + JSON.stringify(s));
        ok(s.indexOf("38;5;") !== -1, "256-color SGR present for 0xF8F8F8");

        // --- wide char that fits: both cells written ---
        // 日 (U+65E5) is 2 cells wide. In a 5-col buffer at col=3 it
        // occupies cols 3-4 — both fit.
        s = Tui.Render.render({ cols: 5, rows: 1, tier: "mono",
            puts: [{ col: 3, row: 0, text: "日" }] });
        ok(s.indexOf("日") !== -1,
           "wide char at col 3 of 5 is emitted: " + JSON.stringify(s));

        // --- wide char at last column: skipped entirely ---
        // 日 at col=4 in a 5-col buffer needs cols 4-5; col 5 is OOB.
        // Before the fix the leader was written but the continuation
        // sentinel was missing, corrupting the emitter's view.
        s = Tui.Render.render({ cols: 5, rows: 1, tier: "mono",
            puts: [{ col: 4, row: 0, text: "日" }] });
        ok(s.indexOf("日") === -1,
           "wide char at last col is skipped: " + JSON.stringify(s));

        // --- detectPalette returns a known value ---
        var p = Tui.Render.detectPalette();
        ok(p === "mono" || p === "16" || p === "256" || p === "truecolor",
           "palette=" + p);

        console.log("OK: tui render");
        exit(0);
    }
}
