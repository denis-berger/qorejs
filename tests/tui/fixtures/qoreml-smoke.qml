import QtQml
import Tui

// Smoke test for the standalone Tui module under the minimal `qoreml` host:
// no qorejs, no QtGui. Qt.quit() (not qorejs exit()) ends the loop.
Screen {
    Label { text: "QOREML_OK" }
    Timer { interval: 100; running: true; onTriggered: Qt.quit() }
}
