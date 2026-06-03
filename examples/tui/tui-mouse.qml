import QtQml 2.15
import Tui 1.0

// Mouse demo — click buttons, scroll the list, see coordinates.
//
// Explicit mode: mouseMode turns terminal tracking on, but each widget must
// opt in with `mouseEnabled: true`.  (For the opposite — everything on by
// default — use `mouseMode: Screen.Implicit` and drop the per-widget flags;
// see examples/tui/tui-gallery.qml.)

Screen {
    id: root
    mouseMode: Screen.Explicit

    Hbox {
        Tui.fillWidth: true
        Tui.fillHeight: true

        Vbox {
            Tui.flexGrow: 1
            Tui.fillHeight: true
            padding: 1

            Label { text: "List (scroll with mouse wheel)"; fg: 0x00CC00 }

            List {
                id: list
                Tui.fillWidth: true
                Tui.fillHeight: true
                mouseEnabled: true
                model: [
                    "Item 01", "Item 02", "Item 03", "Item 04", "Item 05",
                    "Item 06", "Item 07", "Item 08", "Item 09", "Item 10",
                    "Item 11", "Item 12", "Item 13", "Item 14", "Item 15"
                ]
                focus: true
            }
        }

        Vbox {
            Tui.flexGrow: 1
            Tui.fillHeight: true
            padding: 1

            Label { text: "Buttons"; fg: 0x00CC00 }
            Label { text: "" }

            Button {
                text: "One"
                focus: true
                mouseEnabled: true
                onClicked: status.text = "Button One clicked"
            }
            Button {
                text: "Two"
                focus: true
                mouseEnabled: true
                onClicked: status.text = "Button Two clicked"
            }
            Button {
                text: "Three"
                focus: true
                mouseEnabled: true
                onClicked: status.text = "Button Three clicked"
            }
        }
    }

    Label {
        id: status
        Tui.fillWidth: true
        fg: 0x888888
        text: "Click or scroll | Ctrl-C to quit"
    }

    // Fires for clicks on bare screen area (widgets that accept consume).
    onPressed: function(ev) {
        status.text = "Mouse: button=" + ev.button + " at (" + ev.x + "," + ev.y + ")";
    }
    onWheel: function(ev) {
        status.text = "Wheel: delta=" + ev.wheelDelta + " at (" + ev.x + "," + ev.y + ")";
    }

    onInterrupted: Qt.quit()
    Timer { interval: 120000; running: true; onTriggered: Qt.quit() }
}
