import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    mouseMode: Screen.Explicit

    function dbg(msg) {
        var f = new QFile("/tmp/qorejs_mouse_debug.log");
        f.open(QIODevice.WriteOnly | QIODevice.Append);
        f.write(msg + "\n");
        f.close();
    }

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
                model: ["Item 01", "Item 02", "Item 03", "Item 04", "Item 05"]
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
                id: btn1
                text: "One"
                focus: true
                mouseEnabled: true
                onClicked: { root.dbg("ONE CLICKED"); exit(0) }
            }
            Button {
                id: btn2
                text: "Two"
                focus: true
                mouseEnabled: true
                onClicked: { root.dbg("TWO CLICKED"); exit(0) }
            }
            Button {
                id: btn3
                text: "Three"
                focus: true
                mouseEnabled: true
                onClicked: { root.dbg("THREE CLICKED"); exit(0) }
            }
        }
    }

    Component.onCompleted: {
        dbg("btn1: x=" + btn1.x + " y=" + btn1.y + " w=" + btn1.width + " h=" + btn1.height);
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { dbg("TIMEOUT"); exit(1) } }
}
