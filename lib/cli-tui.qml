import QtQml
import Tui

// Tui line front-end for the hierarchical CLI framework (lib/cli.js), the
// sequencing-step-5 host: the *line* CLI, hosted full-terminal in a Tui
// InlineRegion (scrollback transcript above a bottom prompt line) rather than
// the cooked-mode reader. It is the direct sibling of app/qorejs/repl-tui.qml —
// same InlineRegion + Input machinery — but drives a CLI `core` (the object
// cli.tree() returns) through its four-call surface instead of the `repl`
// global: prompt() / dispatch(line) / complete(line, cursor). Because a CLI
// core is a peer to the REPL core (same {prompt, dispatch, complete, help}
// shape), any front-end that hosts one hosts the other.
//
// The core is passed in as `core` (cli.runTui does the createObject wiring).
// This file relies only on the Tui plugin + the injected core object, so it
// loads under any QML host, but in practice qorejs launches it.
InlineRegion {
    id: root
    regionHeight: 1

    // The CLI core: { prompt(), dispatch(line)->string, complete(line,cur), ... }.
    property var core: null

    // In-memory history (oldest first); histIdx -1 == editing a fresh line.
    property var    history: []
    property int    histIdx: -1
    property string draft: ""
    // Tab de-dup: don't re-flood the transcript on a repeated Tab (see repl-tui).
    property string lastTabLine: ""
    property string lastTabShown: ""

    function refreshPrompt() {
        promptLabel.text = root.core ? root.core.prompt() : "> ";
    }

    function recall(text) {
        inp.text = text;
        inp.cursorPosition = text.length;
    }

    // `ls`-style column formatter for a candidate list (lifted from repl-tui):
    // each column only as wide as its own widest entry, column count maximized
    // to fit the terminal width.
    function fmtColumns(cands) {
        var n = cands.length;
        if (n === 0)
            return "";
        var width = root.columns > 0 ? root.columns : 80;
        var gap = 2;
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
        if (nCols === 0) {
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
                if (col < nCols - 1)
                    for (var pad = colw[col] + gap - cands[idx].length; pad > 0; --pad)
                        row += " ";
            }
            lines.push(row);
        }
        return lines.join("\n");
    }

    Component.onCompleted: refreshPrompt()

    onInterrupted: Qt.quit()   // Ctrl-C

    onKeyPressed: (key, text) => {
        if (key === 0x04) Qt.quit();   // Ctrl-D → EOF, ends the session
    }

    Hbox {
        Tui.fillWidth: true
        Label { id: promptLabel; text: "> "; Tui.alignSelf: Tui.AlignCenter }
        Input {
            id: inp
            focus: true
            acceptsTab: true
            Tui.fillWidth: true
            placeholderText: "? for help"

            onAccepted: {
                var line = inp.text;
                inp.text = "";
                root.histIdx = -1;
                if (!root.core)
                    return;

                // Echo the entered line under the CURRENT prompt (dispatch may
                // change the path / mode and thus the prompt for the next line).
                root.log(root.core.prompt() + line);

                var out = root.core.dispatch(line);
                if (out !== "" && out !== undefined) {
                    var outLines = String(out).replace(/\n$/, "").split("\n");
                    for (var j = 0; j < outLines.length; j++)
                        root.log(outLines[j]);
                }
                root.refreshPrompt();

                // Record history (skip an immediate duplicate). Blank lines and
                // JS-mode continuations aren't worth recalling.
                var trimmed = line.replace(/^\s+|\s+$/g, "");
                if (trimmed !== "" &&
                    (root.history.length === 0 ||
                     root.history[root.history.length - 1] !== line))
                    root.history.push(line);
            }

            onUpPressed: {
                if (root.history.length === 0) return;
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

            // Tab: context-sensitive completion via core.complete — child names
            // + verbs at a path, mirroring the '?' help. Extends the common
            // prefix inline; lists candidates in the transcript when ambiguous.
            onTabPressed: {
                if (!root.core) return;
                if (inp.text !== root.lastTabLine) {
                    root.lastTabLine = inp.text;
                    root.lastTabShown = "";
                }
                var comp = root.core.complete(inp.text, inp.cursorPosition);
                if (!comp || comp.candidates.length === 0)
                    return;
                var tail = inp.text.slice(inp.cursorPosition);
                if (comp.candidates.length === 1) {
                    // Unique match: complete the word fully. Add a trailing space
                    // bash-style so the next Tab advances to the next token —
                    // EXCEPT when the candidate already ends with '/' (a container:
                    // keep the cursor right after the slash so Tab keeps drilling
                    // into the subtree).
                    var full = comp.candidates[0];
                    var endsSlash = full.charAt(full.length - 1) === "/";
                    var sep = (endsSlash || tail.charAt(0) === " ") ? "" : " ";
                    inp.text = inp.text.slice(0, comp.start) + full + sep + tail;
                    var cur = comp.start + full.length + sep.length;
                    // If we added no separator but a space already followed, step
                    // over it (not after a '/', where the cursor stays put).
                    if (sep === "" && !endsSlash && tail.charAt(0) === " ")
                        cur += 1;
                    inp.cursorPosition = cur;
                    root.lastTabLine = inp.text;
                    root.lastTabShown = "";
                    return;
                }
                if (comp.common.length > comp.prefix.length) {
                    // Ambiguous but a longer shared prefix — extend inline, no
                    // trailing space (more than one candidate still matches).
                    inp.text = inp.text.slice(0, comp.start) + comp.common + tail;
                    inp.cursorPosition = comp.start + comp.common.length;
                    root.lastTabLine = inp.text;
                    root.lastTabShown = "";
                    return;
                }
                var cols = root.fmtColumns(comp.candidates);
                if (cols !== root.lastTabShown) {
                    root.log(cols);
                    root.lastTabShown = cols;
                }
            }
        }
    }
}
