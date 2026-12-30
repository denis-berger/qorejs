import QtQml
import Tui

// Tab goes from the button "One" to "Two". `focus: true` means that an item takes part in that;
// `activeFocus` is where the focus is. Run with QOREJS_TTY=buffer.
Screen {
    id: root
    Button { id: b1; text: "One"; focus: true }
    Button { id: b2; text: "Two"; focus: true }
    Timer { interval: 50; running: true; onTriggered: {
        var seeded = b1.activeFocus === true && b2.activeFocus === false
        root.ttySendInput("\t")
        var moved = b1.activeFocus === false && b2.activeFocus === true
        console.error((seeded && moved)
            ? "BUFFER_FOCUS_OK"
            : "BUFFER_FOCUS_FAIL seeded=" + seeded + " b1=" + b1.activeFocus + " b2=" + b2.activeFocus)
        Qt.quit()
    } }
}
