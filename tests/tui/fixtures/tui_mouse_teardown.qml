import QtQml 2.15
import Tui 1.0

// Regression: a mouse-enabled Screen must emit the SGR mouse-tracking
// disable sequences (?1006l / ?1002l) on exit. The Screen object is never
// destructed (engine is leaked), so the disable must come from the shared
// raw-mode restore path, not the destructor. Exit via Ctrl-C (byte 0x03).

Screen {
    mouseMode: Screen.Explicit
    Component.onCompleted: console.log("MOUSE_TEARDOWN_READY")
    onInterrupted: exit(0)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
