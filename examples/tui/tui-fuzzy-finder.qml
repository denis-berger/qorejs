import QtQml
import Tui

// A full-screen finder as fzf: type to filter, best matches first. Up and Down select, Enter takes it,
// Esc and Ctrl-C end. Runs with qoreml as well; the list is made up.
//
// More in a row and at the start of a word count more. Each key goes over the whole list, which is fine
// for 130 entries, but not for a file system.

Screen {
    id: root

    // 130 paths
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
        // Which characters to highlight, for each row.
        list.highlightRanges = res.map(function(m) { return m.idx })
        list.currentIndex = 0
    }

    Component.onCompleted: recompute()

    Vbox {
        padding: 1
        Tui.fillHeight: true       // bind the column to the screen height so the
        Tui.fillWidth: true        // List below gets a bounded viewport to fill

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

        // Scrolls by itself, and highlights what matched (plans/done/017-tui-styled-text.md).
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

    // Gives the terminal back if it is forgotten.
    Timer { interval: 120000; running: true; onTriggered: Qt.exit(1) }
}
