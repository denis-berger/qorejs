import QtQml 2.15
import Tui 1.0 as T
import TuiQml 1.0

// A click on a pure-QML Button must fire clicked() when mouse is enabled.
T.Screen {
    id: root
    mouseMode: T.Screen.Implicit
    Component.onCompleted: console.log("READY")

    Button {
        text: "OK"
        focus: true
        onClicked: { console.log("QMLBTN_CLICKED"); exit(0); }
    }

    Timer { interval: 4000; running: true; onTriggered: { console.log("TIMEOUT"); exit(1); } }
}
