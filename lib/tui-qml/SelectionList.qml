// The look of SelectionList. `host` is the widget, which has the state, scrolls and says how a row
// looks (rowStyle()): see lib/tui/widgets/selectionlist.cpp.
import QtQml
import Tui

Item {
    id: root

    readonly property var hModel: host ? host.model : []

    contentHeight: hModel.length
    contentWidth: {
        var max = 0;
        for (var i = 0; i < hModel.length; ++i)
            max = Math.max(max, 4 + Render.textWidth(hModel[i]));   // "[x] " + label
        return max;
    }

    onPaintRequested: function(p) {
        var scroll = host.scrollOffset();
        for (var r = 0; r < p.height() && scroll + r < hModel.length; ++r) {
            var index = scroll + r;
            var s = host.rowStyle(index);
            p.text(0, r, host.isSelected(index) ? resolvedToggleOn() : resolvedToggleOff(),
                   s.fg, s.bg, s.attrs);
            p.text(3, r, " " + hModel[index], s.fg, s.bg, s.attrs);
        }
    }
}
