import QtQml 2.15
import Tui 1.0

// Mouse click in a TextEdit positions the cursor at the clicked cell.

Screen {
    id: root
    mouseMode: Screen.Explicit

    TextEdit {
        id: te
        mouseEnabled: true
        focus: true
        Tui.fillWidth: true
        Tui.fillHeight: true
        text: "abc\ndef\nghijkl"
        onCursorRowChanged: {
            // Click targets line index 2, column 3.
            if (cursorRow === 2 && cursorCol === 3) {
                console.error("TEXTEDIT_CURSOR_2_3");
                exit(0);
            }
        }
    }

    onInterrupted: exit(1)
    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
