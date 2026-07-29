import Tui

// Dynamically created focusable child for focus-destroy.qml. `text` is proxied
// so the parent can assert the keys actually reached it before the destroy.
Item {
    property alias text: inp.text
    Input { id: inp; focus: true }
}
