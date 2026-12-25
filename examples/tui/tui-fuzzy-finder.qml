import QtQml
import Tui

// fzf-style full-screen fuzzy finder — the Claude-Code "search mode" shape.
//
// Type to filter; matches are subsequence-scored (consecutive runs and
// word-boundary hits score higher) and re-sorted live. Up/Down move the
// selection (forwarded from the focused Input), Enter selects, Esc/Ctrl-C
// aborts. Runs under qorejs AND bare qoreml (no JS globals, no Qore bindings) —
// the candidate list is synthesized so the demo is self-contained.
//
// Framework stress-test notes (gaps this surfaced) are at the bottom.

Screen {
    id: root

    // ---- candidate corpus (synthetic, 130 "paths") --------------------
    property var all: {
        var dirs  = ["src", "lib", "app", "tests", "docs", "examples",
                     "build", "include", "scripts", "vendor"]
        var mids  = ["core", "net", "tui", "qml", "render", "input", "widget",
                     "parser", "engine", "worker", "config", "util", "model"]
        var names = ["main", "index", "handler", "client", "server", "buffer",
                     "stream", "session", "context", "registry", "factory",
                     "adapter", "loader", "cache", "queue"]
        var exts  = ["cpp", "h", "js", "qml", "json", "md"]
        var out = []
        for (var i = 0; i < dirs.length; ++i)
            for (var j = 0; j < mids.length; ++j) {
                var n = names[(i * 7 + j * 3) % names.length]
                var e = exts[(i + j) % exts.length]
                out.push(dirs[i] + "/" + mids[j] + "/" + n + "." + e)
            }
        return out
    }

    property var matches: []          // [{ text, score, idx:[matched positions] }]
    property var sel: matches.length > 0 && list.currentIndex < matches.length
                      ? matches[list.currentIndex] : null   // current selection

    // ---- fuzzy scorer: subsequence match + boundary/run bonuses --------
    function score(query, s) {
        if (query.length === 0)
            return { score: 0, idx: [] }
        var q = query.toLowerCase(), t = s.toLowerCase()
        var qi = 0, idx = [], run = 0, sc = 0
        for (var ti = 0; ti < t.length && qi < q.length; ++ti) {
            if (t[ti] === q[qi]) {
                idx.push(ti)
                var boundary = ti === 0 || "/_-. ".indexOf(t[ti - 1]) >= 0
                sc += 1 + run * 2 + (boundary ? 3 : 0)   // reward runs + boundaries
                run += 1
                qi += 1
            } else {
                run = 0
            }
        }
        if (qi < q.length) return null                   // not a subsequence
        sc -= (s.length - query.length) * 0.05           // mild brevity bias
        return { score: sc, idx: idx }
    }

    function recompute() {
        var q = inp.text, res = []
        for (var i = 0; i < all.length; ++i) {
            var m = score(q, all[i])
            if (m) res.push({ text: all[i], score: m.score, idx: m.idx })
        }
        res.sort(function(a, b) { return b.score - a.score })
        if (res.length > 400) res = res.slice(0, 400)    // cap for paint cost
        matches = res
        list.model = res.map(function(m) { return m.text })
        // matched character positions, one array per row → styled spans
        list.highlightRanges = res.map(function(m) { return m.idx })
        list.currentIndex = 0
    }

    Component.onCompleted: recompute()

    Vbox {
        padding: 1
        Tui.fillHeight: true       // bind the column to the screen height so the
        Tui.fillWidth: true        // List below gets a bounded viewport to fill

        // prompt line: a static glyph + the live query Input
        Hbox {
            Label { text: "❯ "; fg: 0x00FF87 }
            Input {
                id: inp
                Tui.fillWidth: true
                focus: true
                placeholderText: "fuzzy filter…"
                onTextChanged: root.recompute()
                onAccepted: {
                    if (root.sel) console.log(root.sel.text)
                    Qt.exit(0)
                }
                onUpPressed:   list.currentIndex = Math.max(0, list.currentIndex - 1)
                onDownPressed: list.currentIndex = Math.min(root.matches.length - 1,
                                                            list.currentIndex + 1)
            }
        }

        Label {
            text: root.matches.length + "/" + root.all.length
            fg: 0x6C6C6C
        }

        // results — native List handles scrolling, the selection marker, AND
        // per-row matched-character highlighting via highlightRanges (the
        // styled-spans primitive — see plans/done/017-tui-styled-text.md). Every row
        // bolds its matched chars, like fzf / Claude-Code search.
        List {
            id: list
            Tui.fillHeight: true
            Tui.fillWidth: true
            selectedFg: 0x00FF87
            highlightFg: 0xFFD75F
            highlightAttrs: Attr.Bold
        }

        Label { text: "↑/↓ select · Enter accept · Esc quit"; fg: 0x4E4E4E }
    }

    onKeyPressed: function(key, text) {
        if (key === Key.Escape) Qt.exit(1)
    }
    onInterrupted: Qt.exit(1)

    // safety net so a forgotten terminal restores itself
    Timer { interval: 120000; running: true; onTriggered: Qt.exit(1) }
}

// ---------------------------------------------------------------------------
// What this stress-tested (where the framework pinched):
//
// (1) Styled text runs — RESOLVED. List/Label used to paint one fg/bg per row,
//     so per-character match highlighting was impossible without one Label per
//     glyph. Now the styled-spans primitive (Label.spans / List.highlightRanges
//     + highlightFg/Bg/Attrs, see plans/done/017-tui-styled-text.md) bolds the matched
//     chars in every row directly. A BBCode markup string that compiles to the
//     same spans is noted there as later work.
//
// (2) Filtering is synchronous. Re-scoring the whole corpus on every keystroke
//     is fine at 130 items, but a real recursive walk of a large tree would
//     block paint, and V4 has no async/await (quirk #2) to debounce it
//     cleanly. Framework ask: an incremental/async model, or a debounce timer
//     helper.
//
// (3) List.model is a flat QStringList. The score/idx metadata still lives in
//     a parallel JS array (`matches`) indexed by currentIndex. A richer model
//     (objects, or a delegate that sees the backing item) would remove the
//     bookkeeping.
// ---------------------------------------------------------------------------
