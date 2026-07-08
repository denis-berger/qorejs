import QtQml
import Tui

// Headless focus-navigation proof (no PTY): script a Tab via ttySendInput,
// assert activeFocus moved from Button "One" to Button "Two". Run under
// QOREJS_TTY=buffer. In this framework `focus: true` means "participates in the
// Tab chain" (collectFocusableItems collects focus()==true items), so BOTH
// buttons set it; grantInitialFocus seeds activeFocus on the first (b1).
// activeFocus (not `focus`) is the live-focus observable moved by Tab/focusNext.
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
