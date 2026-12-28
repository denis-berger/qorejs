import QtQml
import Tui

Screen {
    id: root
    property int clicks: 0
    mouseMode: Screen.Implicit
    Vbox {
        Label { text: "clicked " + root.clicks }
        Button { text: "More"; focus: true; onClicked: root.clicks++ }
    }
}
