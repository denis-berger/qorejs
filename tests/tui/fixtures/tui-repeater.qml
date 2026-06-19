import QtQml 2.15
import Tui 1.0

// Verify Repeater creates delegates at the right position.
// Layout: Header | 3 delegate Labels | Footer

Screen {
    id: root
    property int selected: 0

    Vbox {
        padding: 1

        Label { text: "Header"; fg: 0x00FF00 }
        Repeater {
            model: 3
            Label {
                text: (index === root.selected ? "> " : "  ") + "item " + index
                fg: index === root.selected ? 0x00FF00 : 0xCCCCCC
            }
        }
        Label { text: "Footer"; fg: 0xFFFF00 }
    }

    onKeyPressed: function(key, text) {
        if (key === Key.Down)
            root.selected = (root.selected + 1) % 3
        else if (key === Key.Enter)
            exit(0)
    }

    onInterrupted: exit(0)

    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
