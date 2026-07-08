import QtQml
import Tui

// Headless text-entry proof (no PTY): focus an Input, script printable keys via
// ttySendInput, assert input.text absorbed them. Run under QOREJS_TTY=buffer.
Screen {
    id: root
    Input { id: inp; focus: true }
    Timer { interval: 50; running: true; onTriggered: {
        root.ttySendInput("hello")
        console.error(inp.text === "hello"
            ? "BUFFER_INPUT_OK"
            : "BUFFER_INPUT_FAIL text='" + inp.text + "'")
        Qt.quit()
    } }
}
