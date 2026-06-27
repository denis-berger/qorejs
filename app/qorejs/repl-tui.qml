import QtQml
import Tui

// Tui front-end for `qorejs -i` on an interactive terminal. An InlineRegion
// keeps a normal scrollback transcript above a bottom input line, so it feels
// like Node/Claude-Code rather than owning the whole screen. All evaluation
// goes through the shared `repl` global (Repl::evaluateLogged / isComplete) —
// the exact same core the cooked-mode front-end and the telnet sample use —
// so this layer only adds editing, history, and multi-line continuation.
//
// Runs only under qorejs (it relies on the `repl`, `Sys`, `QFile`/`QTextStream`
// globals); the host-agnostic Tui plugin itself stays unaware of any of this.
InlineRegion {
    id: root
    regionHeight: 1

    // Accumulated source awaiting a complete (brace-balanced) block.
    property string buffer: ""
    // Submitted complete entries, oldest first; -1 index == editing a fresh line.
    property var    history: []
    property int    histIdx: -1
    property string draft: ""

    function histPath() {
        var home = Sys.getenv("HOME");
        return home === "" ? "" : home + "/.config/qorejs/history";
    }

    // Best-effort persistence — any I/O failure is silently ignored. Entries are
    // JSON-encoded one per line so multi-line blocks and quotes survive a round
    // trip cleanly.
    function loadHistory() {
        try {
            var p = histPath();
            if (p === "") return;
            var f = new QFile(p);
            if (!f.open(QIODevice.ReadOnly | QIODevice.Text)) return;
            var ts = new QTextStream(f);
            var all = ts.readAll();
            f.close();
            var lines = all.split("\n");
            for (var i = 0; i < lines.length; i++) {
                if (lines[i] === "") continue;
                try { history.push(JSON.parse(lines[i])); } catch (e) { /* skip */ }
            }
        } catch (e) { /* no history file yet */ }
    }

    function appendHistory(src) {
        try {
            var p = histPath();
            if (p === "") return;
            Fs.mkpath(p.substring(0, p.lastIndexOf("/")));
            var f = new QFile(p);
            if (!f.open(QIODevice.WriteOnly | QIODevice.Append | QIODevice.Text)) return;
            var ts = new QTextStream(f);
            ts.write(JSON.stringify(src) + "\n");
            ts.flush();
            f.close();
        } catch (e) { /* ignore */ }
    }

    function setPromptContinuation(cont) {
        promptLabel.text = cont ? "... " : "> ";
    }

    function recall(text) {
        inp.text = text;
        inp.cursorPosition = text.length;
    }

    function evaluate(src) {
        // The entered source was already echoed line-by-line (see onAccepted),
        // so here we only surface the captured console output (r.log) and the
        // result value (r.result).
        var r = repl.evaluateLogged(src);
        if (r.log !== "") {
            var logLines = r.log.replace(/\n$/, "").split("\n");
            for (var j = 0; j < logLines.length; j++)
                root.log(logLines[j]);
        }
        if (r.result !== "")
            root.log(r.result);
    }

    // Column-format a candidate list for the transcript, `ls`-style: each column
    // is only as wide as its own widest entry (2-space gap), and the column count
    // is maximized to fit the terminal width. So one long name widens only its
    // column instead of inflating the whole grid, and more columns pack in.
    function fmtColumns(cands) {
        var n = cands.length;
        if (n === 0)
            return "";
        var width = root.columns > 0 ? root.columns : 80;
        var gap = 2;

        // Pick the most columns that fit. Row-major layout: column `col` holds
        // indices col, nCols+col, 2*nCols+col, … so its width is the max over those.
        var nCols = 0, colw = [];
        var maxCols = Math.min(n, Math.floor((width + gap) / (1 + gap)));
        for (var c = maxCols; c >= 1; --c) {
            var w = [], total = 0, ok = true;
            for (var col = 0; col < c; ++col) {
                var mx = 0;
                for (var idx = col; idx < n; idx += c)
                    if (cands[idx].length > mx)
                        mx = cands[idx].length;
                w.push(mx);
                total += mx + (col < c - 1 ? gap : 0);
                if (total > width) { ok = false; break; }
            }
            if (ok) { nCols = c; colw = w; break; }
        }
        if (nCols === 0) {                       // a single name is wider than the terminal
            nCols = 1;
            var m0 = 0;
            for (var i0 = 0; i0 < n; ++i0)
                if (cands[i0].length > m0)
                    m0 = cands[i0].length;
            colw = [m0];
        }

        var rows = Math.ceil(n / nCols);
        var lines = [];
        for (var r = 0; r < rows; ++r) {
            var row = "";
            for (var col = 0; col < nCols; ++col) {
                var idx = r * nCols + col;
                if (idx >= n)
                    break;
                row += cands[idx];
                if (col < nCols - 1)            // pad to this column's width + gap
                    for (var pad = colw[col] + gap - cands[idx].length; pad > 0; --pad)
                        row += " ";
            }
            lines.push(row);
        }
        return lines.join("\n");
    }

    Component.onCompleted: loadHistory()

    onInterrupted: Qt.quit()   // Ctrl-C

    // Ctrl-D (EOT, byte 0x04) ends the session like Node's REPL. The framework
    // delivers it as a control key code; modifiers aren't forwarded to QML, but
    // the code itself is unambiguous.
    onKeyPressed: (key, text) => { if (key === 0x04) Qt.quit(); }

    Hbox {
        Tui.fillWidth: true
        Label { id: promptLabel; text: "> "; Tui.alignSelf: Tui.AlignCenter }
        Input {
            id: inp
            focus: true
            acceptsTab: true   // receive Tab for completion instead of focus-nav
            Tui.fillWidth: true
            placeholderText: ".help for commands, .exit to quit"

            onAccepted: {
                var line = inp.text;
                inp.text = "";
                root.histIdx = -1;

                // Echo the just-entered line into the transcript immediately so
                // multi-line blocks stay visible as they're typed (the Input
                // itself only ever shows the current line). Skip a blank fresh
                // line to avoid an empty "> " in the scrollback.
                var cont = root.buffer !== "";
                if (line !== "" || cont)
                    root.log((cont ? "... " : "> ") + line);

                root.buffer += line + "\n";
                if (!repl.isComplete(root.buffer)) {
                    root.setPromptContinuation(true);
                    return;
                }

                var src = root.buffer.trim();
                root.buffer = "";
                root.setPromptContinuation(false);
                if (src === "") return;

                if (src === ".exit" || src === ".quit") { Qt.quit(); return; }
                if (src === ".help") {
                    root.log(".exit / .quit    quit the REPL (Ctrl-C / Ctrl-D too)");
                    root.log(".help            this message");
                    root.log("Up/Down recall history; Tab completes; expressions print.");
                    root.log("Editing: Ctrl-A/E start/end, Ctrl-B/F char, Ctrl-W word,");
                    root.log("         Ctrl-U/K kill to start/end.");
                    root.log("No async/await (V4): Promise results auto-print on resolve.");
                    return;
                }

                // Record into history (skip an immediate duplicate) and persist.
                if (root.history.length === 0 ||
                    root.history[root.history.length - 1] !== src) {
                    root.history.push(src);
                    root.appendHistory(src);
                }
                root.evaluate(src);
            }

            // History recall — only on a fresh (non-continuation) line.
            onUpPressed: {
                if (root.buffer !== "" || root.history.length === 0) return;
                if (root.histIdx === -1) {
                    root.draft = inp.text;
                    root.histIdx = root.history.length - 1;
                } else if (root.histIdx > 0) {
                    root.histIdx--;
                }
                root.recall(root.history[root.histIdx]);
            }
            onDownPressed: {
                if (root.histIdx === -1) return;
                if (root.histIdx < root.history.length - 1) {
                    root.histIdx++;
                    root.recall(root.history[root.histIdx]);
                } else {
                    root.histIdx = -1;
                    root.recall(root.draft);
                }
            }

            // Tab completion: complete the identifier at the cursor against
            // global scope or the dotted base's members. Extends the common
            // prefix inline; lists candidates in the transcript when ambiguous.
            onTabPressed: {
                var c = repl.complete(inp.text, inp.cursorPosition);
                if (c.candidates.length === 0) {
                    // No identifier to complete — maybe the cursor sits inside a
                    // call. Offer signature help for Qt methods
                    // (e.g. "f.open(|" -> "bool open(int)").
                    var s = repl.signature(inp.text, inp.cursorPosition);
                    if (s.signatures.length > 0)
                        root.log(s.signatures.join("\n"));
                    return;
                }
                if (c.common.length > c.prefix.length) {
                    inp.text = inp.text.slice(0, c.start) + c.common
                             + inp.text.slice(inp.cursorPosition);
                    inp.cursorPosition = c.start + c.common.length;
                }
                if (c.candidates.length === 1)
                    return;                          // uniquely completed
                if (c.candidates.length > 40)        // flood guard
                    root.log("[" + c.candidates.length + " completions]");
                else
                    root.log(root.fmtColumns(c.candidates));
            }
        }
    }
}
