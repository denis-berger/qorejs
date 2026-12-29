// The look of Spinner. `host` is the widget, which has the timer and says what to draw
// (frameText()): see lib/tui/widgets/spinner.cpp.
import Tui

Item {
    id: root

    readonly property int hStyle: host ? host.style : 0
    readonly property int hFrame: host ? host.frameIndex : 0
    readonly property int hFg:    host ? host.fg : -1
    readonly property int hBg:    host ? host.bg : -1

    contentWidth: 1
    contentHeight: 1

    onHFrameChanged: requestRender()
    onHStyleChanged: requestRender()
    onHFgChanged: requestRender()
    onHBgChanged: requestRender()

    onPaintRequested: function(p) {
        var base = resolveThemed("base", hFg, hBg, 0);
        var acc = resolveSecondary("accent", base);
        p.text(0, 0, host.frameText(), acc.fg, acc.bg, acc.attrs);
    }
}
