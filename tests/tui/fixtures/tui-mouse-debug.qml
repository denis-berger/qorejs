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
            Label { text: "Left" }
        }

        Vbox {
            Tui.flexGrow: 1
            Tui.fillHeight: true
            padding: 1
            Label { text: "Buttons" }
            Label { text: "" }
            Button {
                id: btn
                text: "One"
                focus: true
                mouseEnabled: true
                onClicked: {
                    dbg("CLICKED");
                    exit(0);
                }
            }
        }
    }

    Component.onCompleted: {
        dbg("btn: x=" + btn.x + " y=" + btn.y + " w=" + btn.width + " h=" + btn.height + " mouseEnabled=" + btn.mouseEnabled);
    }

    onPressed: function(ev) {
        dbg("screen-mouse: b=" + ev.button + " col=" + ev.x + " row=" + ev.y);
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { dbg("TIMEOUT"); exit(1); } }
}
