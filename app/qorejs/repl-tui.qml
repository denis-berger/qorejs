import QtQml
import Tui
import "modal-host.js" as ModalHost

// The REPL on a terminal (docs/qorejs/08-repl.md): the transcript above, the input below. The
// evaluation is in the global `repl` (lib/qore-runtime/repl.*), as for the line reader.
InlineRegion {
    id: root
    regionHeight: 1

    // Accumulated source awaiting a complete (brace-balanced) block.
    property string buffer: ""
    // Submitted complete entries, oldest first; -1 index == editing a fresh line.
    property var    history: []
    property int    histIdx: -1
    property string draft: ""
    // What the last Tab printed, and for which line: pressed again, it prints nothing new.
    property string lastTabLine: ""
    property string lastTabShown: ""
    // Ctrl+R. The query is typed into the Input, each new match is printed above. Enter takes it,
    // Esc or Ctrl+G gives up.
    property bool   searching: false
    property string searchQuery: ""
    property int    searchIdx: -1          // current match index into history, -1 none
    property string preSearchText: ""      // line being edited when search began
    property string lastSearchLog: ""      // de-dup: don't re-log the same match

    function histPath() {
        var home = Sys.getenv("HOME");
        return home === "" ? "" : home + "/.config/qorejs/history";
    }

    // Best effort, errors are ignored. One JSON string per line, since an entry may have several.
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
        // The source is in the transcript already (onAccepted).
        var r = repl.evaluateLogged(src);
        if (r.log !== "") {
            var logLines = r.log.replace(/\n$/, "").split("\n");
            for (var j = 0; j < logLines.length; j++)
                root.log(logLines[j]);
        }
        if (r.result !== "")
            root.log(r.result);
    }

    // Like `ls`: as many columns as fit, each as wide as its widest entry.
    function fmtColumns(cands) {
        var n = cands.length;
        if (n === 0)
            return "";
        var width = root.columns > 0 ? root.columns : 80;
        var gap = 2;

        // Row by row: column `col` has the entries col, nCols + col, 2 * nCols + col, …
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

    // --- Ctrl-R reverse-incremental history search ---------------------------
    // The newest entry before `fromIdx` that contains the query, case ignored.
    function findMatch(query, fromIdx) {
        var q = query.toLowerCase();
        for (var i = fromIdx - 1; i >= 0; --i)
            if (root.history[i].toLowerCase().indexOf(q) >= 0)
                return i;
        return -1;
    }
    function showSearchMatch(idx) {
        root.searchIdx = idx;
        var line = idx >= 0 ? root.history[idx] : "(no matching history)";
        if (line !== root.lastSearchLog) {     // skip re-logging an unchanged match
            root.log(line);
            root.lastSearchLog = line;
        }
    }
    function enterSearch() {
        root.preSearchText = inp.text;
        root.searchQuery = "";
        root.searchIdx = -1;
        root.lastSearchLog = "";
        inp.text = "";                         // the Input now holds the query
        root.searching = true;
        promptLabel.text = "(i-search) ";
        root.showSearchMatch(root.findMatch("", root.history.length));
    }
    function runSearch() {
        if (!root.searching)
            return;
        root.searchQuery = inp.text;
        root.showSearchMatch(root.findMatch(root.searchQuery, root.history.length));
    }
    function nextSearchMatch() {
        root.showSearchMatch(root.findMatch(root.searchQuery, root.searchIdx));
    }
    function exitSearch() {
        root.searching = false;
        promptLabel.text = "> ";
    }
    function acceptSearch() {
        var line = root.searchIdx >= 0 ? root.history[root.searchIdx] : root.searchQuery;
        root.exitSearch();                     // clears `searching` before we touch inp.text
        inp.text = line;
        inp.cursorPosition = line.length;
    }
    function abortSearch() {
        root.exitSearch();
        inp.text = root.preSearchText;
        inp.cursorPosition = root.preSearchText.length;
    }

    // --- modal TUI launched from a REPL line (plans/done/019-tui-from-repl.md) ---
    //
    // Shared with lib/cli-tui.qml: lib/modal-host.js. tui.open() runs within repl.evaluate(), in
    // onAccepted below, so TuiHost asks for the modal only when that is over.
    property var modalSpec: null

    function modalFail(msg) { tui.fail("tui.open: " + msg); }

    function closeModal(result, error) {
        ModalHost.close(root.modalSpec, result, error);
    }

    Connections {
        // `tui` exists only when the host installed it (TuiHost::install).
        target: (typeof tui !== "undefined") ? tui : null
        function onModalRequested(url, props) {
            ModalHost.open(root.modalSpec, url, props, tui.settle, root.modalFail);
        }
        function onModalCloseRequested() { root.closeModal(undefined, "tui.close()"); }
    }

    Component.onCompleted: {
        loadHistory();
        root.modalSpec = { region: root, input: inp, promptRow: promptRow };
    }

    // Ctrl+C cancels a modal, else clears what is typed, and on an empty line ends the session.
    quitOnInterrupt: false
    onInterrupted: {
        if (ModalHost.isUp(root.modalSpec)) { root.closeModal(undefined, "interrupted"); return; }
        if (root.searching) { root.abortSearch(); return; }
        if (inp.text === "" && root.buffer === "") { Qt.quit(); return; }
        root.log(promptLabel.text + inp.text + "^C");
        root.buffer = "";
        inp.text = "";
        root.histIdx = -1;
        promptLabel.text = "> ";
    }

    onKeyPressed: (key, text) => {
        if (ModalHost.isUp(root.modalSpec)) {
            ModalHost.forwardKey(root.modalSpec, key, text);
            return;                           // the modal owns the keys
        }
        if (key === 0x04) { Qt.quit(); return; }             // Ctrl-D → EOF
        if (key === 0x12) {                                   // Ctrl-R → reverse search
            if (root.searching) root.nextSearchMatch();
            else root.enterSearch();
            return;
        }
        if (root.searching && (key === 0x07 || key === 0x1b))  // Ctrl-G / Esc → abort
            root.abortSearch();
    }

    Hbox {
        id: promptRow
        Tui.fillWidth: true
        Label { id: promptLabel; text: "> "; Tui.alignSelf: Tui.AlignCenter }
        Input {
            id: inp
            focus: true
            acceptsTab: true   // receive Tab for completion instead of focus-nav
            Tui.fillWidth: true
            placeholderText: ".help for commands, .exit to quit"
            onTextChanged: { if (root.searching) root.runSearch(); }   // Ctrl-R query

            onAccepted: {
                if (root.searching) { root.acceptSearch(); return; }   // recall match, don't eval
                var line = inp.text;
                inp.text = "";
                root.histIdx = -1;

                // Into the transcript at once, so that a block can be seen while it is typed. No
                // empty "> " for an empty line.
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
                    root.log("Up/Down recall history; Ctrl-R reverse-search; Tab completes.");
                    root.log("Editing: Ctrl-A/E start/end, Ctrl-B/F char, Ctrl-W word,");
                    root.log("         Ctrl-U/K kill to start/end.");
                    root.log("No async/await (V4): Promise results auto-print on resolve.");
                    return;
                }

                // Not the same twice in a row.
                if (root.history.length === 0 ||
                    root.history[root.history.length - 1] !== src) {
                    root.history.push(src);
                    root.appendHistory(src);
                }
                root.evaluate(src);
            }

            // History recall — only on a fresh (non-continuation) line.
            onUpPressed: {
                if (root.searching) return;          // Ctrl-R owns history during search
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
                if (root.searching) return;          // Ctrl-R owns history during search
                if (root.histIdx === -1) return;
                if (root.histIdx < root.history.length - 1) {
                    root.histIdx++;
                    root.recall(root.history[root.histIdx]);
                } else {
                    root.histIdx = -1;
                    root.recall(root.draft);
                }
            }

            // Completes the identifier as far as it is unique, else lists the candidates.
            onTabPressed: {
                if (inp.text !== root.lastTabLine) {
                    root.lastTabLine = inp.text;
                    root.lastTabShown = "";
                }
                var c = repl.complete(inp.text, inp.cursorPosition);
                if (c.candidates.length === 0) {
                    // No identifier. Within a call, show its signature: "f.open(|" -> "bool open(int)".
                    var s = repl.signature(inp.text, inp.cursorPosition);
                    if (s.signatures.length > 0) {
                        var sig = s.signatures.join("\n");
                        if (sig !== root.lastTabShown) {
                            root.log(sig);
                            root.lastTabShown = sig;
                        }
                    }
                    return;
                }
                if (c.common.length > c.prefix.length) {
                    inp.text = inp.text.slice(0, c.start) + c.common
                             + inp.text.slice(inp.cursorPosition);
                    inp.cursorPosition = c.start + c.common.length;
                    root.lastTabLine = inp.text;   // line changed by the completion
                    root.lastTabShown = "";
                    return;
                }
                if (c.candidates.length === 1)
                    return;                          // uniquely completed
                if (c.candidates.length > 40) {      // flood guard
                    var many = "[" + c.candidates.length + " completions]";
                    if (many !== root.lastTabShown) {
                        root.log(many);
                        root.lastTabShown = many;
                    }
                } else {
                    var cols = root.fmtColumns(c.candidates);
                    if (cols !== root.lastTabShown) {
                        root.log(cols);
                        root.lastTabShown = cols;
                    }
                }
            }
        }
    }
}
