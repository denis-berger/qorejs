import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    Component.onCompleted: console.log("READY")
    property int n: 2

    Vbox {
        Label { text: "Header" }
        Repeater {
            id: rep
            model: root.n
            Label { text: "d" + index }
        }
        Label { text: "Footer" }
    }

    onKeyPressed: function(key, text) {
        if (key === 103) {  // 'g' = grow
            root.n = 4
        } else if (key === Key.Enter) {
            console.log("COUNT:" + rep.count)
            console.log("INSPECT:" + inspect())
            exit(0)
        }
    }

    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
