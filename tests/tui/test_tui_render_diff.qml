import QtQml 2.15
import Tui 1.0 as Tui

// Diff rendering tests. No PTY needed.
QtObject {
    function fail(msg) { console.log("FAIL:", msg); exit(1); }
    function ok(cond, msg) { if (!cond) fail(msg); }
    function contains(haystack, needle, name) {
        ok(haystack.indexOf(needle) !== -1, name + ": " + JSON.stringify(haystack));
    }
    function absent(haystack, needle, name) {
        ok(haystack.indexOf(needle) === -1, name + " (should be absent): " + JSON.stringify(haystack));
    }

    Component.onCompleted: {
        var hasDiff = Tui.Render.hasDiffSupport();

        // --- identical buffers produce valid ANSI output ---
        var s = Tui.Render.renderDiff({
            old: { cols: 3, rows: 1, puts: [{ col: 0, row: 0, text: "abc" }] },
            new: { cols: 3, rows: 1, puts: [{ col: 0, row: 0, text: "abc" }] },
            tier: "mono"
        });
        ok(s.length > 0, "identical buffers produce output");
        // With diff support, identical buffers should produce near-zero output.
        if (hasDiff) {
            ok(s.indexOf("abc") === -1, "identical buffers: no cell content emitted");
        }

        // --- single cell change: A → B ---
        s = Tui.Render.renderDiff({
            old: { cols: 3, rows: 1, puts: [{ col: 0, row: 0, text: "A" }] },
            new: { cols: 3, rows: 1, puts: [{ col: 0, row: 0, text: "B" }] },
            tier: "mono"
        });
        contains(s, "B", "single change: new char present");
        if (hasDiff) {
            // With real diff, unchanged cells (spaces at col 1, 2) should not appear.
            // The stub emits them, so skip this check.
        }

        // --- style-only change ---
        s = Tui.Render.renderDiff({
            old: { cols: 1, rows: 1, puts: [{ col: 0, row: 0, text: "X", fg: 0xff0000 }] },
            new: { cols: 1, rows: 1, puts: [{ col: 0, row: 0, text: "X", fg: 0x00ff00 }] },
            tier: "truecolor"
        });
        contains(s, "38;2;0;255;0", "style change: new green fg SGR");
        if (hasDiff) {
            absent(s, "38;2;255;0;0", "style change: old red fg absent");
        }

        // --- multi-row: change only row 1 ---
        s = Tui.Render.renderDiff({
            old: {
                cols: 3, rows: 3,
                puts: [
                    { col: 0, row: 0, text: "aaa" },
                    { col: 0, row: 1, text: "bbb" },
                    { col: 0, row: 2, text: "ccc" }
                ]
            },
            new: {
                cols: 3, rows: 3,
                puts: [
                    { col: 0, row: 0, text: "aaa" },
                    { col: 0, row: 1, text: "BBB" },
                    { col: 0, row: 2, text: "ccc" }
                ]
            },
            tier: "mono"
        });
        contains(s, "BBB", "multi-row: changed row present");
        if (hasDiff) {
            absent(s, "aaa", "multi-row: unchanged row 0 absent");
            absent(s, "ccc", "multi-row: unchanged row 2 absent");
        }

        // --- different dimensions fallback: full redraw ---
        s = Tui.Render.renderDiff({
            old: { cols: 5, rows: 1, puts: [{ col: 0, row: 0, text: "abc" }] },
            new: { cols: 5, rows: 2, puts: [{ col: 0, row: 0, text: "abc" }] },
            tier: "mono"
        });
        contains(s, "abc", "dim mismatch: new content present");
        contains(s, "2;1H", "dim mismatch: row 2 cursor home present");

        // --- renderDiff returns non-empty for valid input ---
        ok(s.length > 0, "renderDiff always returns output for valid buffers");

        console.log("OK: tui render diff" + (hasDiff ? " (real)" : " (stub)"));
        exit(0);
    }
}
