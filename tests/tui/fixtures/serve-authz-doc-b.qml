import QtQml
import Tui

// Principal→document map fixture (§6 knob 2): the "admin" doc. Distinct marker
// so test-serve-authz-doc.sh can tell it served the right one. Declares
// `principal` (§6 knob 1) and renders it.

Screen {
    id: screen
    signal done()
    property string principal

    Label { text: "DOC_B principal=" + (principal || "(none)") }

    onKeyPressed: (key, text) => { if (text === "q") screen.done() }
    onInterrupted: screen.done()
}
