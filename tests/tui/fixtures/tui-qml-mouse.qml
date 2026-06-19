import QtQml
import Tui

// A click on a C++ Button must fire clicked() when mouse is enabled.
Screen {
    id: root
    mouseMode: Screen.Implicit
    Component.onCompleted: console.log("READY")

    Button {
        text: "OK"
        focus: true
        onClicked: { console.log("QMLBTN_CLICKED"); exit(0); }
    }

    Timer { interval: 4000; running: true; onTriggered: { console.log("TIMEOUT"); exit(1); } }
}
