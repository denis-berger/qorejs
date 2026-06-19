import QtQml 2.15
import Tui 1.0

// Mouse click in an Input positions the cursor at the clicked cell.

Screen {
    id: root
    mouseMode: Screen.Explicit

    Input {
        id: inp
        mouseEnabled: true
        focus: true
        Tui.fillWidth: true
        text: "hello world"
        onCursorPositionChanged: {
            // Click targets column 4 (after "hell").
            if (cursorPosition === 4) {
                console.error("INPUT_CURSOR_4");
                exit(0);
            }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
