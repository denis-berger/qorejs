import QtQml
import Tui

// At the end the terminal has to be told to stop reporting the mouse (?1006l, ?1002l). A Screen is
// never destroyed, so that cannot be in its destructor. Ends with Ctrl-C.

Screen {
    mouseMode: Screen.Explicit
    Component.onCompleted: console.log("MOUSE_TEARDOWN_READY")
    onInterrupted: exit(0)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
