import Tui

Item {
    contentWidth: 6
    contentHeight: 1
    onPaintRequested: (p) => p.text(0, 0, "<" + host.text + ">")
}
