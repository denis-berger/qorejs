import QtQml 2.15
import Tui 1.0

// Insert key toggles overwrite mode; a typed char then replaces (not shifts).
// Driven by stdin: ESC[2~ (Insert), then 'X'.  Cursor starts at col 0.

Screen {
    id: root

    Input {
        id: inp
        focus: true
        Tui.fillWidth: true
        text: "abc"
        onTextChanged: {
            // Overwrite at col 0 replaces 'a' -> "Xbc" (length preserved).
            if (overwriteMode && text === "Xbc") {
                console.error("OVERWRITE_INPUT_OK");
                exit(0);
            }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
