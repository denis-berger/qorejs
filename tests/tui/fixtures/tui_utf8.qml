import QtQml 2.15
import Tui 1.0

Screen {
    id: root
    Component.onCompleted: console.log("READY")

    onKeyPressed: function(key, text) {
        console.log("TEXT:" + lastText)
        if (lastText.length > 0 && lastText.charCodeAt(0) > 127) {
            console.log("UTF8_OK")
            exit(0)
        }
    }

    Timer { interval: 5000; running: true; onTriggered: exit(1) }
}
