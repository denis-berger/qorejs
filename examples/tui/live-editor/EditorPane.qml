import QtQml 2.15
import Tui 1.0

Item {
    id: editorRoot

    property alias source: textEdit.text
    property alias cursorRow: textEdit.cursorRow
    property alias cursorCol: textEdit.cursorCol

    TextEdit {
        id: textEdit
        Tui.fillWidth: true
        Tui.fillHeight: true
        focus: true
        fg: 0xDDDDDD
        bg: 0x1E1E1E
        onTextChanged: editorRoot.sourceChanged()
    }
}
