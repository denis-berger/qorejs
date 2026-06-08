import QtQml 2.15
import Tui 1.0
import TuiQml 1.0

// Behavior proof for the QML Input: typed chars update `text`, Enter emits
// accepted(), and the focused widget drives the real hardware cursor (a
// blinking-bar DECSCUSR, ESC[5 q, in insert mode). The harness sends "hi\r".
Screen {
    id: root
    hardwareCursor: true

    Input {
        id: inp
        focus: true
        onAccepted: {
            if (text === "hi") { console.error("INPUT_TYPE_OK"); exit(0); }
            else { console.error("FAIL: text=" + JSON.stringify(text)); exit(1); }
        }
    }

    Component.onCompleted: console.error("READY")
    Timer { interval: 6000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1); } }
}
