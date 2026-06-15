// C++ widgets rendered through the TuiQml DefaultSkin. Every skinnable widget —
// the leaves (Label/Button/...) and the data/text widgets (Input/TextEdit/List/
// Table) — has a host-only skin appearance: the C++ widget stays canonical (owns
// state + behavior), and the skin reads it through `host` and paints the chrome.
// Apply DefaultSkin and the whole UI restyles with zero behavior change.
//
//   qorejs examples/tui/tui-qml-widgets.qml
//
// `focus: true` opts each widget into the Tab ring. Tab advances OK → Cancel →
// Quit → Input → List → Table → TextEdit; the multi-line TextEdit consumes Tab
// (it indents) and arrows (cursor), so leave it with Shift-Tab. Type in
// Input/TextEdit, arrow through List/Table, Enter to accept, Ctrl-C quit.
import QtQml
import Tui
import TuiQml as Q

Screen {
    id: root
    skin: Q.DefaultSkin {}
    mouseMode: Screen.Implicit

    Vbox {
        padding: 1
        spacing: 1

        Label { text: "C++ widgets via the TuiQml default skin"; fg: 0x00FF00 }
        Label { id: status; text: "Tab between fields, Enter to accept" }

        Hbox {
            spacing: 2
            Button { text: "OK";     focus: true; onClicked: status.text = "OK clicked" }
            Button { text: "Cancel"; focus: true; onClicked: status.text = "Cancel clicked" }
            Button { text: "Quit";   focus: true; onClicked: Qt.quit() }
        }

        // Input: type, then Enter reports the text through the status label.
        Input {
            id: inp
            focus: true
            placeholderText: "type, then Enter"
            onAccepted: status.text = "input: " + inp.text
        }

        // List + Table side by side: arrow-key navigation, Enter to accept.
        Hbox {
            spacing: 2
            List {
                id: lst
                focus: true
                model: ["alpha", "beta", "gamma", "delta"]
                onAccepted: status.text = "picked: " + lst.currentItem
            }
            Table {
                id: tbl
                focus: true
                columns: [{ header: "Widget", width: 8, key: "w" }, { header: "Skin", width: 4, key: "s" }]
                model: [{ w: "Input", s: "yes" }, { w: "List", s: "yes" }, { w: "Table", s: "yes" }]
                onAccepted: status.text = "row: " + tbl.currentItem.w
            }
        }

        // TextEdit: multi-line editor (Tab indents, arrows move the cursor).
        // Its skin appearance paints the host's lines + a synthetic cursor when
        // focused. Placed last in the Tab ring since it absorbs Tab/arrows.
        TextEdit {
            id: editor
            focus: true
            text: "TuiQml default skin\nrenders host state\nfor every widget"
            Tui.fillWidth: true
        }

        Label { text: "Ctrl-C to quit"; fg: 0x888888 }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 30000; running: true; onTriggered: Qt.quit() }
}
