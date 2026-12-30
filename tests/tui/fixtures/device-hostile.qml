// A device whose names get in the way of what is generated from it (plans/009-tui-remote.md §6.2):
//
//   setLedOn()  would be the setter of `ledOn`. The method wins, and there is no setter.
//   (as, a0)    a keyword as a parameter, next to one that is named like its replacement
//   _hidden     is not published
//
// Names that QML itself refuses, as only C++ can have them: tests/test-device-codegen.js.
import QtQml

QtObject {
    id: root

    objectName: "Hostile"

    property bool ledOn: false
    property string label: "hostile"
    property string _hidden: "never streamed"

    // Takes the name the generated setter wanted.
    function setLedOn(v) { root.ledOn = v; return root.ledOn }

    // `root` is the generated document's own id; `a0` is what the fallback would synthesize for it.
    function join(root, a0) { return String(root) + "|" + String(a0) }

    signal fired(string root, int a0)

    property var _tick: Timer {
        interval: 300; running: true; repeat: true
        onTriggered: root.fired("tick", 1)
    }
}
