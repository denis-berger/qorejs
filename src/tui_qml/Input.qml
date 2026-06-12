// Pure-QML reimplementation of Tui.Input, built on the base Item.
// Single-line text field with a real hardware cursor (driven via the base
// cursorScreen{Col,Row}/cursorShape properties).  Falls back to a synthetic
// painted cursor (modifyAttrs) inside clipping viewports where the hardware
// cursor is unavailable.
// Compare src/tui/widgets/input.cpp — same text/placeholder/maximumLength/
// cursorPosition/overwriteMode semantics, horizontal scroll, ensureCursorVisible.
import Tui 1.0

Item {
    id: root

    property string text: ""
    property string placeholderText: ""
    property int fg: -1
    property int bg: -1
    property int maximumLength: 0      // 0 = unlimited
    property int cursorPosition: 0
    property bool overwriteMode: false
    signal accepted()

    // Fixed single row; minimum 3 cells so the cursor cell stays visible even
    // without an enclosing Tui.fillWidth (matches the C++ Yoga minWidth 3).
    height: 1
    Tui.minimumWidth: 3

    property int _scrollOffset: 0

    // Keep cursorPosition in range and the viewport following it.
    onCursorPositionChanged: { _clampCursor(); _ensureVisible(); _syncCursor(); requestRender(); }
    onTextChanged:           { _clampCursor(); _ensureVisible(); _syncCursor(); requestRender(); }
    onOverwriteModeChanged:  { _syncCursor(); requestRender(); }
    // Geometry/focus changes move the absolute cursor cell.
    onActiveFocusChanged:    _syncCursor();
    onXChanged:              _syncCursor();
    onYChanged:              _syncCursor();
    onWidthChanged:          { _ensureVisible(); _syncCursor(); }

    function _clampCursor() {
        var v = Math.max(0, Math.min(cursorPosition, text.length));
        if (v !== cursorPosition) cursorPosition = v;
    }
    function _ensureVisible() {
        if (width <= 0) return;
        if (cursorPosition < _scrollOffset) _scrollOffset = cursorPosition;
        else if (cursorPosition - _scrollOffset >= width)
            _scrollOffset = cursorPosition - width + 1;
    }
    // Report the hardware cursor cell (absolute screen coords) when focused.
    function _syncCursor() {
        if (!activeFocus || width <= 0) return;
        var col = cursorPosition - _scrollOffset;
        if (col < 0 || col >= width) return;
        cursorScreenCol = x + col;
        cursorScreenRow = y;
        cursorShape = overwriteMode ? 1 : 5;   // blinking block / blinking bar
    }

    onPaintRequested: function(p) {
        var s = resolveThemed("base", root.fg, root.bg, 0);
        p.fill(' ', s.fg, s.bg);
        if (text.length === 0 && placeholderText.length > 0) {
            var mu = resolveMuted(s);
            p.text(0, 0, placeholderText, mu.fg, mu.bg, mu.attrs);
        } else {
            p.text(0, 0, text.substring(_scrollOffset), s.fg, s.bg, s.attrs);
        }
        // Synthetic cursor inside clipping viewports (where the hardware cursor
        // is off).  OR-merges Reverse (overwrite) or Underline (insert) into the
        // cell's attrs, preserving its char/fg/bg.
        if (activeFocus && !hardwareCursorActive()) {
            var col = cursorPosition - _scrollOffset;
            if (col >= 0 && col < width)
                p.modifyAttrs(col, 0, overwriteMode ? 16 : 8);
        }
    }

    onKeyPressed: function(key, text) {
        // Printable character input (ASCII codes sit below Key.Escape).
        if (key < Key.Escape && text.length > 0) {
            // Overwrite mode replaces chars under the cursor (up to end of text)
            // instead of shifting them right.
            var overwritten = root.overwriteMode
                ? Math.min(text.length, root.text.length - root.cursorPosition) : 0;
            if (root.maximumLength > 0
                && root.text.length - overwritten >= root.maximumLength) {
                root.acceptKey();
                return;
            }
            root.text = root.text.slice(0, root.cursorPosition)
                + text
                + root.text.slice(root.cursorPosition + overwritten);
            root.cursorPosition += text.length;
            root.acceptKey();
            return;
        }

        switch (key) {
        case Key.Insert:
            root.overwriteMode = !root.overwriteMode; root.acceptKey(); break;
        case Key.Backspace:
            if (root.cursorPosition > 0) {
                root.text = root.text.slice(0, root.cursorPosition - 1)
                    + root.text.slice(root.cursorPosition);
                root.cursorPosition -= 1;
            }
            root.acceptKey(); break;
        case Key.Delete:
            if (root.cursorPosition < root.text.length)
                root.text = root.text.slice(0, root.cursorPosition)
                    + root.text.slice(root.cursorPosition + 1);
            root.acceptKey(); break;
        case Key.Left:  root.cursorPosition -= 1; root.acceptKey(); break;
        case Key.Right: root.cursorPosition += 1; root.acceptKey(); break;
        case Key.Home:  root.cursorPosition = 0; root.acceptKey(); break;
        case Key.End:   root.cursorPosition = root.text.length; root.acceptKey(); break;
        case Key.Enter: root.accepted(); root.acceptKey(); break;
        // Up/Down (and other keys) are left unconsumed so they bubble to
        // directional focus navigation, matching the C++ widget.
        }
    }

    onPressed: function(ev) {
        root.cursorPosition = root._scrollOffset + (ev.x - root.x);
    }
}
