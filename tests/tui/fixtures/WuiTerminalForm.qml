import QtQml
import Tui

Screen {
    id: root
    property int clicks: 0
    property alias value: input.text
    mouseMode: Screen.Implicit
    Vbox {
        Tui.fillWidth: true
        Label { text: "日本 ▲ " + root.columns + " columns" }
        Input { id: input; focus: true; Tui.fillWidth: true }
        Button { text: "Press"; focus: true; onClicked: root.clicks++ }
        Label { text: "clicks: " + root.clicks }
    }
}
