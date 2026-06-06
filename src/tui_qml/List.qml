// Pure-QML reimplementation of Tui.List, built on the base Item.
// Single-select string list with keyboard/mouse navigation and scrolling.
// Compare src/tui/widgets/list.cpp — same model/currentIndex/prefix semantics,
// scroll offset, ensureVisible, and selection highlight (reverse when focused).
import Tui 1.0

Item {
    id: root

    property var model: []            // array of strings
    property int currentIndex: 0
    readonly property string currentItem:
        (currentIndex >= 0 && currentIndex < model.length) ? model[currentIndex] : ""
    readonly property int count: model.length
    property int fg: -1
    property int bg: -1
    property int selectedFg: -1
    property int selectedBg: -1
    property string prefix: "> "
    signal accepted()

    property int _scroll: 0

    readonly property int _prefW: Render.textWidth(prefix)
    contentWidth: {
        var max = 0;
        for (var i = 0; i < model.length; ++i) {
            var w = _prefW + Render.textWidth(model[i]);
            if (w > max) max = w;
        }
        return max;
    }
    contentHeight: model.length

    // Clamp + scroll-follow whenever the selection or model changes.
    onCurrentIndexChanged: { _clamp(); _ensureVisible(); requestRender(); }
    onModelChanged: { _clamp(); _ensureVisible(); requestLayout(); }

    function _clamp() {
        var v = model.length === 0 ? 0 : Math.max(0, Math.min(currentIndex, model.length - 1));
        if (v !== currentIndex) currentIndex = v;
    }
    function _ensureVisible() {
        if (height <= 0) return;
        if (currentIndex < _scroll) _scroll = currentIndex;
        else if (currentIndex >= _scroll + height) _scroll = currentIndex - height + 1;
    }

    onPaintRequested: function(p) {
        if (model.length === 0) return;
        var spaces = " ".repeat(_prefW);
        for (var r = 0; r < p.height(); ++r) {
            var idx = _scroll + r;
            if (idx >= model.length) break;
            var sel = (idx === currentIndex);
            var rfg = root.fg, rbg = root.bg, attrs = 0;
            if (sel) {
                if (root.selectedFg >= 0) rfg = root.selectedFg;
                if (root.selectedBg >= 0) rbg = root.selectedBg;
                if (root.activeFocus) attrs |= 16; // AttrReverse
            }
            p.text(0, r, sel ? root.prefix : spaces, rfg, rbg, attrs);
            p.text(_prefW, r, model[idx], rfg, rbg, attrs);
        }
    }

    onKeyPressed: function(key, text) {
        var pg = Math.max(1, height);
        switch (key) {
        case Key.Up:       currentIndex = currentIndex - 1; root.acceptKey(); break;
        case Key.Down:     currentIndex = currentIndex + 1; root.acceptKey(); break;
        case Key.Home:     currentIndex = 0; root.acceptKey(); break;
        case Key.End:      currentIndex = model.length - 1; root.acceptKey(); break;
        case Key.PageUp:   currentIndex = currentIndex - pg; root.acceptKey(); break;
        case Key.PageDown: currentIndex = currentIndex + pg; root.acceptKey(); break;
        case Key.Enter:    root.accepted(); root.acceptKey(); break;
        }
    }

    onPressed: function(ev) {
        var idx = _scroll + (ev.y - root.y);
        if (idx >= 0 && idx < model.length) currentIndex = idx;
    }
    onWheel: function(ev) {
        if (ev.wheelDelta > 0) currentIndex = currentIndex - 3;
        else if (ev.wheelDelta < 0) currentIndex = currentIndex + 3;
    }
}
