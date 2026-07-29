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
    // Tab-completion de-dup: the input line + display text shown by the last
    // TAB, so a repeated TAB on an unchanged line doesn't flood the transcript
    // (e.g. f.open( + TAB×N would otherwise print "bool open(int)" N times).
    property string lastTabLine: ""
    property string lastTabShown: ""
    // Ctrl-R reverse-incremental search. Host-owned (the Input stays REPL-
    // unaware): the query is typed in the Input, each distinct match is echoed
    // to the transcript, Enter recalls the current match, Esc/Ctrl-G aborts.
    property bool   searching: false
    property string searchQuery: ""
    property int    searchIdx: -1          // current match index into history, -1 none
    property string preSearchText: ""      // line being edited when search began
    property string lastSearchLog: ""      // de-dup: don't re-log the same match
    // The live modal launched by tui.open(), or null. While non-null the prompt
    // is hidden, the region owns the whole terminal, and the modal owns the keys.
    property var    modal: null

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

    // --- Ctrl-R reverse-incremental history search ---------------------------
    // Newest history is at the high end. findMatch scans from fromIdx-1 toward 0
    // (older) for the first entry containing the query (case-insensitive); an
    // empty query matches the newest entry below fromIdx.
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

    // --- modal TUI launched from a REPL line (plans/tui-from-repl.md) ---
    //
    // The whole handshake is deferred: `tui.open(url, props)` runs inside
    // Repl::evaluate, inside onAccepted below, so TuiHost emits modalRequested
    // over a queued connection and we only touch the tree once that unwound.
    //
    // A modal is an ordinary Tui document that declares `signal done(var result)`,
    // funnels every close path through one emitter, and never calls Qt.quit()
    // (that would end the REPL, not the modal) — the same contract as
    // examples/dialog.qml.
    function openModal(url, props) {
        var comp = Qt.createComponent(url);
        if (comp.status === Component.Error) {
            tui.fail("tui.open: " + comp.errorString().trim());
            return;
        }

        // Take the whole terminal BEFORE creating the modal, so its
        // Component.onCompleted already sees the fullscreen size, and hide the
        // prompt. Focus must be dropped explicitly: Input.focus is already true,
        // and setting an already-true focus is a no-op, so re-showing later
        // would not re-request it.
        inp.focus = false;
        promptRow.visible = false;
        root.fullscreen = true;

        var view = comp.createObject(root, props || {});
        if (!view) {
            root.restorePrompt();
            tui.fail("tui.open: failed to instantiate " + url);
            return;
        }
        if (view.done === undefined) {
            view.destroy();
            root.restorePrompt();
            tui.fail("tui.open: " + url + " must declare `signal done(var result)`");
            return;
        }

        root.modal = view;
        root.adopt(view);   // createObject only sets the QObject parent
        // The modal's own `focus: true` was applied while it had no screen, so
        // nothing requested focus for it; the prompt is hidden, so the first
        // focusable in tree order is now inside the modal.
        root.grantInitialFocus();
        view.done.connect(function (result) { root.closeModal(result, null); });
    }

    // Single teardown funnel. `error` non-null rejects instead of resolving.
    function closeModal(result, error) {
        if (root.modal === null) return;
        var view = root.modal;
        root.modal = null;
        view.destroy();
        root.restorePrompt();
        if (error !== null && error !== undefined) tui.fail(error);
        else tui.settle(result);
    }

    function restorePrompt() {
        root.fullscreen = false;   // replays anything log()'d while fullscreen
        promptRow.visible = true;
        inp.focus = true;
    }

    Connections {
        // `tui` exists only when the host installed it (TuiHost::install).
        target: (typeof tui !== "undefined") ? tui : null
        function onModalRequested(url, props) { root.openModal(url, props); }
        function onModalCloseRequested() { root.closeModal(undefined, "tui.close()"); }
    }

    Component.onCompleted: loadHistory()

    // Ctrl-C. While a modal is up it cancels the modal, not the session — a
    // stuck modal must not be a reason to lose the REPL.
    onInterrupted: {
        if (root.modal !== null) { root.closeModal(undefined, "interrupted"); return; }
        Qt.quit();
    }

    // Ctrl-D (EOT, byte 0x04) ends the session like Node's REPL. The framework
    // delivers it as a control key code; modifiers aren't forwarded to QML, but
    // the code itself is unambiguous.
    onKeyPressed: (key, text) => {
        if (root.modal !== null) return;                      // the modal owns the keys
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
                    root.log("Up/Down recall history; Ctrl-R reverse-search; Tab completes.");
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

            // Tab completion: complete the identifier at the cursor against
            // global scope or the dotted base's members. Extends the common
            // prefix inline; lists candidates in the transcript when ambiguous.
            onTabPressed: {
                // Repeated TAB on an unchanged line would re-print the same
                // candidate list or signature (f.open( + TAB×N → "bool open(int)"
                // ×N). Remember what we last showed for this line and skip an
                // identical re-display.
                if (inp.text !== root.lastTabLine) {
                    root.lastTabLine = inp.text;
                    root.lastTabShown = "";
                }
                var c = repl.complete(inp.text, inp.cursorPosition);
                if (c.candidates.length === 0) {
                    // No identifier to complete — maybe the cursor sits inside a
                    // call. Offer signature help for Qt methods
                    // (e.g. "f.open(|" -> "bool open(int)").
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
