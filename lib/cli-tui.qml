import QtQml
import Tui
import "modal-host.js" as ModalHost

// lib/cli-tui.qml — the line front-end of a CLI tree (lib/cli.js), put up by cli.runTui(). It is
// app/qorejs/repl-tui.qml with the tree in place of the `repl` global.
InlineRegion {
    id: root
    regionHeight: 1

    // What cli.tree() returns.
    property var core: null

    // The oldest first; histIdx -1: a new line.
    property var    history: []
    property int    histIdx: -1
    property string draft: ""
    // A second Tab with nothing new prints nothing.
    property string lastTabLine: ""
    property string lastTabShown: ""

    // What a line has to say, at once or when its verb is done.
    function show(text) {
        if (text)
            String(text).replace(/\n$/, "").split("\n").forEach(function (l) { root.log(l); });
    }

    function refreshPrompt() {
        promptLabel.text = root.core ? root.core.prompt() : "> ";
    }

    function recall(text) {
        inp.text = text;
        inp.cursorPosition = text.length;
    }

    // The candidates in columns, as `ls` does it: as many as fit.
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

    // --- a document over the prompt (core.openModal) ------------------------
    // lib/modal-host.js does it. A verb runs in core.dispatch(), in onAccepted below, so the
    // request waits for a Timer until that is over.
    property var modalSpec: null       // built in Component.onCompleted (ids)
    property var pendingModal: null    // {url, props, settle, fail}

    function openModal(url, props, settle, fail) {
        if (ModalHost.isUp(root.modalSpec) || root.pendingModal !== null) {
            fail("a modal is already open");
            return;
        }
        root.pendingModal = { url: url, props: props, settle: settle, fail: fail };
        modalTimer.start();
    }

    function startModal() {
        var req = root.pendingModal;
        root.pendingModal = null;
        if (!req) return;
        ModalHost.open(root.modalSpec, req.url, req.props, req.settle, req.fail);
    }

    // Ctrl-C before the Timer has fired, as when the key came together with the line.
    function cancelPendingModal(reason) {
        var req = root.pendingModal;
        if (!req) return;
        root.pendingModal = null;
        modalTimer.stop();
        req.fail(reason);
    }

    function closeModal(result, error) {
        ModalHost.close(root.modalSpec, result, error);
    }

    Timer {
        id: modalTimer
        interval: 0
        repeat: false
        onTriggered: root.startModal()
    }

    Component.onCompleted: {
        refreshPrompt();
        root.modalSpec = { region: root, input: inp, promptRow: promptRow,
                           onClosed: refreshPrompt };
        if (root.core && typeof root.core.setModalHandler === "function")
            root.core.setModalHandler(root.openModal);
    }

    // Ctrl-C cancels a modal and leaves the session as it is.
    quitOnInterrupt: false
    onInterrupted: {
        if (ModalHost.isUp(root.modalSpec)) { root.closeModal(undefined, "interrupted"); return; }
        if (root.pendingModal !== null) { root.cancelPendingModal("interrupted"); return; }
        // What is typed goes first, as in a shell; on an empty line the session ends.
        var block = root.core && root.core.cancelLine();
        if (inp.text === "" && !block) { Qt.quit(); return; }
        root.log(promptLabel.text + inp.text + "^C");
        inp.text = "";
        root.histIdx = -1;
        root.refreshPrompt();
    }

    onKeyPressed: (key, text) => {
        if (ModalHost.isUp(root.modalSpec)) {
            ModalHost.forwardKey(root.modalSpec, key, text);
            return;                        // the modal owns the keys
        }
        if (root.pendingModal !== null)
            return;                        // a modal is one loop turn away
        if (key === 0x04) Qt.quit();   // Ctrl-D → EOF, ends the session
    }

    Hbox {
        id: promptRow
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

                // With the prompt of now: the line may change it.
                root.log(root.core.prompt() + line);

                root.show(root.core.dispatch(line, root.show));
                root.refreshPrompt();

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
                    // With a space behind it, so that the next Tab goes on with the next word,
                    // but not after the '/' of a folder.
                    var full = comp.candidates[0];
                    var endsSlash = full.charAt(full.length - 1) === "/";
                    var sep = (endsSlash || tail.charAt(0) === " ") ? "" : " ";
                    inp.text = inp.text.slice(0, comp.start) + full + sep + tail;
                    var cur = comp.start + full.length + sep.length;
                    // A space that is there already is stepped over.
                    if (sep === "" && !endsSlash && tail.charAt(0) === " ")
                        cur += 1;
                    inp.cursorPosition = cur;
                    root.lastTabLine = inp.text;
                    root.lastTabShown = "";
                    return;
                }
                if (comp.common.length > comp.prefix.length) {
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
