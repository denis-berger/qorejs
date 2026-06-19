import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    Component.onCompleted: console.log("READY")

    Vbox {
        Item {
            id: first
            focus: true
        }
        Item {
            id: second
            focus: true
            onActiveFocusChanged: {
                if (activeFocus)
                    console.log("SECOND_FOCUSED")
            }
        }
    }

    onKeyPressed: function(key, text) {
        if (key === 104) {  // 'h' = hide first item
            first.visible = false
        } else if (key === Key.Enter) {
            exit(0)
        }
    }

    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
