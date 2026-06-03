import QtQml 2.15
import Tui 1.0

// Insert key toggles overwrite mode in TextEdit; a typed char replaces the
// char under the cursor.  Driven by stdin: ESC[2~ (Insert), then 'X'.

Screen {
    id: root

    TextEdit {
        id: te
        focus: true
        Tui.fillWidth: true
        Tui.fillHeight: true
        text: "abc"
        onTextChanged: {
            // Overwrite at row 0 col 0 replaces 'a' -> "Xbc".
            if (overwriteMode && text === "Xbc") {
                console.error("OVERWRITE_TEXTEDIT_OK");
                exit(0);
            }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
