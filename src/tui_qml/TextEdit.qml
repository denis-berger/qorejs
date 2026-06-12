// Pure-QML reimplementation of Tui.TextEdit, built on the base Item.
// Multi-line, wide-char-aware editor with a real hardware cursor (driven via
// the base cursorScreen{Col,Row}/cursorShape).  Falls back to a synthetic
// painted cursor (modifyAttrs) inside clipping viewports where the hardware
// cursor is unavailable.
// Compare src/tui/widgets/textedit.cpp — same text/lineCount/cursorRow/cursorCol/
// readOnly/overwriteMode semantics, self-measuring (max line width × line count),
// vertical scroll, Tab→4 spaces, and Enter/Backspace/Delete line splitting/merging.
import Tui 1.0

Item {
    id: root

    // Two-way text <-> lines: _lines is the source of truth; `text` mirrors it.
    property var _lines: [""]
    property string text: ""
    property bool _internalText: false

    readonly property int lineCount: _lines.length
    property int cursorRow: 0          // caret line (characters, read-only API)
    property int cursorCol: 0          // caret column (characters, read-only API)
    property bool readOnly: false
    property bool overwriteMode: false
    property int fg: -1
    property int bg: -1

    // Tab is delivered to this widget (inserts spaces) rather than moving focus.
    acceptsTab: true

    property int _scrollOffset: 0

    // Self-size to content (installs the base Yoga measure func).
    contentWidth: {
        var max = 0;
        for (var i = 0; i < _lines.length; ++i) {
            var w = Render.textWidth(_lines[i]);
            if (w > max) max = w;
        }
        return max;
    }
    contentHeight: _lines.length

    onTextChanged: {
        if (_internalText) return;
        var ls = text.split("\n");
        if (ls.length === 0) ls = [""];
        _lines = ls;
        _clampCaret();
        _ensureVisible();
        _syncCursor();
        requestLayout();
    }
    onOverwriteModeChanged: { _syncCursor(); requestRender(); }
    onActiveFocusChanged:   _syncCursor();
    onXChanged:             _syncCursor();
    onYChanged:             _syncCursor();
    onWidthChanged:         { _ensureVisible(); _syncCursor(); }
    onHeightChanged:        { _ensureVisible(); _syncCursor(); }

    function _line() { return _lines[cursorRow]; }
    function _clampCaret() {
        if (cursorRow >= _lines.length) cursorRow = _lines.length - 1;
        if (cursorRow < 0) cursorRow = 0;
        if (cursorCol > _lines[cursorRow].length) cursorCol = _lines[cursorRow].length;
        if (cursorCol < 0) cursorCol = 0;
    }
    function _ensureVisible() {
        if (height <= 0) return;
        if (cursorRow < _scrollOffset) _scrollOffset = cursorRow;
        else if (cursorRow >= _scrollOffset + height) _scrollOffset = cursorRow - height + 1;
    }
    // Hardware cursor cell (absolute screen coords), wide-char aware via
    // Render.textWidth of the line prefix up to the caret.
    function _syncCursor() {
        if (!activeFocus || width <= 0 || height <= 0) return;
        var visRow = cursorRow - _scrollOffset;
        if (visRow < 0 || visRow >= height) return;
        var col = Render.textWidth(_lines[cursorRow].substring(0, cursorCol));
        if (col < 0 || col >= width) return;
        cursorScreenCol = x + col;
        cursorScreenRow = y + visRow;
        cursorShape = overwriteMode ? 1 : 5;   // blinking block / blinking bar
    }
    // Commit the current _lines array back to the `text` property.
    function _commitText() {
        _internalText = true;
        text = _lines.join("\n");
        _internalText = false;
    }
    // Replace _lines with a (mutated) copy so the var-property change fires.
    function _setLines(ls) { _lines = ls; }

    onPaintRequested: function(p) {
        var s = resolveThemed("base", root.fg, root.bg, 0);
        p.fill(' ', s.fg, s.bg);
        for (var r = 0; r < p.height(); ++r) {
            var idx = _scrollOffset + r;
            if (idx >= _lines.length) break;
            p.text(0, r, _lines[idx], s.fg, s.bg, s.attrs);
        }
        // Synthetic cursor inside clipping viewports (where the hardware cursor
        // is off).  Wide-char-aware column computation via Render.textWidth.
        if (activeFocus && !hardwareCursorActive()) {
            var visRow = cursorRow - _scrollOffset;
            if (visRow >= 0 && visRow < height) {
                var col = Render.textWidth(_lines[cursorRow].substring(0, cursorCol));
                if (col >= 0 && col < width)
                    p.modifyAttrs(col, visRow, overwriteMode ? 16 : 8);
            }
        }
    }

    onKeyPressed: function(key, text) {
        var pg = Math.max(1, height);
        var ls;
        // Navigation works in both normal and readOnly mode; owned by the widget
        // at boundaries (no directional-focus escape), matching the C++ widget.
        switch (key) {
        case Key.Up:
            if (cursorRow > 0) { cursorRow -= 1; _clampCaret(); _ensureVisible(); _syncCursor(); requestRender(); }
            root.acceptKey(); return;
        case Key.Down:
            if (cursorRow < _lines.length - 1) { cursorRow += 1; _clampCaret(); _ensureVisible(); _syncCursor(); requestRender(); }
            root.acceptKey(); return;
        case Key.Left:
            if (cursorCol > 0) cursorCol -= 1;
            else if (cursorRow > 0) { cursorRow -= 1; cursorCol = _line().length; }
            _ensureVisible(); _syncCursor(); requestRender(); root.acceptKey(); return;
        case Key.Right:
            if (cursorCol < _line().length) cursorCol += 1;
            else if (cursorRow < _lines.length - 1) { cursorRow += 1; cursorCol = 0; }
            _ensureVisible(); _syncCursor(); requestRender(); root.acceptKey(); return;
        case Key.Home:
            cursorCol = 0; _syncCursor(); requestRender(); root.acceptKey(); return;
        case Key.End:
            cursorCol = _line().length; _syncCursor(); requestRender(); root.acceptKey(); return;
        case Key.PageUp:
            cursorRow = Math.max(0, cursorRow - pg); _clampCaret(); _ensureVisible(); _syncCursor(); requestRender();
            root.acceptKey(); return;
        case Key.PageDown:
            cursorRow = Math.min(_lines.length - 1, cursorRow + pg); _clampCaret(); _ensureVisible(); _syncCursor(); requestRender();
            root.acceptKey(); return;
        }

        if (root.readOnly) return;   // edit keys bubble when read-only

        if (key === Key.Insert) { root.overwriteMode = !root.overwriteMode; root.acceptKey(); return; }

        if (key === Key.Tab) {
            ls = _lines.slice();
            ls[cursorRow] = ls[cursorRow].slice(0, cursorCol) + "    " + ls[cursorRow].slice(cursorCol);
            cursorCol += 4;
            _setLines(ls); _commitText(); _ensureVisible(); _syncCursor(); requestLayout();
            root.acceptKey(); return;
        }

        // Printable character input (0x20+ excludes control bytes).
        if (key >= 0x20 && key < Key.Escape && text.length > 0) {
            var overwritten = root.overwriteMode
                ? Math.min(text.length, root._line().length - root.cursorCol) : 0;
            ls = _lines.slice();
            ls[cursorRow] = ls[cursorRow].slice(0, cursorCol) + text
                + ls[cursorRow].slice(cursorCol + overwritten);
            cursorCol += text.length;
            _setLines(ls); _commitText(); _ensureVisible(); _syncCursor(); requestLayout();
            root.acceptKey(); return;
        }

        switch (key) {
        case Key.Enter:
            ls = _lines.slice();
            var tail = ls[cursorRow].slice(cursorCol);
            ls[cursorRow] = ls[cursorRow].slice(0, cursorCol);
            ls.splice(cursorRow + 1, 0, tail);
            cursorRow += 1; cursorCol = 0;
            _setLines(ls); _commitText(); _ensureVisible(); _syncCursor(); requestLayout();
            root.acceptKey(); return;
        case Key.Backspace:
            if (cursorCol > 0) {
                ls = _lines.slice();
                ls[cursorRow] = ls[cursorRow].slice(0, cursorCol - 1) + ls[cursorRow].slice(cursorCol);
                cursorCol -= 1;
                _setLines(ls); _commitText(); _ensureVisible(); _syncCursor(); requestLayout();
            } else if (cursorRow > 0) {
                ls = _lines.slice();
                var prevLen = ls[cursorRow - 1].length;
                ls[cursorRow - 1] += ls[cursorRow];
                ls.splice(cursorRow, 1);
                cursorRow -= 1; cursorCol = prevLen;
                _setLines(ls); _commitText(); _ensureVisible(); _syncCursor(); requestLayout();
            }
            root.acceptKey(); return;
        case Key.Delete:
            if (cursorCol < _line().length) {
                ls = _lines.slice();
                ls[cursorRow] = ls[cursorRow].slice(0, cursorCol) + ls[cursorRow].slice(cursorCol + 1);
                _setLines(ls); _commitText(); requestLayout();
            } else if (cursorRow < _lines.length - 1) {
                ls = _lines.slice();
                ls[cursorRow] += ls[cursorRow + 1];
                ls.splice(cursorRow + 1, 1);
                _setLines(ls); _commitText(); requestLayout();
            }
            root.acceptKey(); return;
        }
    }

    onPressed: function(ev) {
        var relRow = ev.y - root.y;
        var lineIdx = root._scrollOffset + relRow;
        if (relRow < 0 || lineIdx < 0 || lineIdx >= root._lines.length) return;
        root.cursorRow = lineIdx;
        // Map the clicked cell to a character index, honoring wide chars.
        var target = Math.max(0, ev.x - root.x);
        var line = root._lines[lineIdx];
        var w = 0, idx = 0;
        while (idx < line.length) {
            var cw = Render.textWidth(line[idx]);
            if (cw < 0) cw = 0;
            if (w + cw > target) break;
            w += cw; idx += 1;
        }
        root.cursorCol = idx;
        root._ensureVisible(); root._syncCursor(); requestRender();
    }
    onWheel: function(ev) {
        var delta = (ev.wheelDelta > 0) ? -3 : 3;
        root.cursorRow = Math.max(0, Math.min(root.cursorRow + delta, root._lines.length - 1));
        root.cursorCol = Math.min(root.cursorCol, root._line().length);
        root._ensureVisible(); root._syncCursor(); requestRender();
    }
}
