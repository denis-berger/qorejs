// A device whose member NAMES fight the generated proxy — the collision cases
// codegen has to survive end-to-end (plans/009-tui-remote.md §6.2, "one name
// space"). A QML object can hold ONE member per name, and the proxy adds
// generated setters to whatever the device already declared, so the device can
// take a name the client wanted:
//
//   setLedOn()  — the device declares the method the `ledOn` setter would be.
//                 Precedence is properties -> signals -> methods -> setters, so
//                 the METHOD wins and the setter is dropped (recorded in the
//                 generated source). The app still gets a working setLedOn — the
//                 device's, returning a Promise instead of writing locally.
//   (as, a0)    — a parameter named after a QML keyword, beside one already
//                 named like the synthesized fallback. Both are rewritten, and
//                 the rewrite must not produce a duplicate parameter (a syntax
//                 error in the module, i.e. no types and no UI at all).
//   _hidden     — the leading-underscore convention: dropped device-side, so it
//                 never reaches codegen.
//
// The purely-illegal names (a property called `function`, a member colliding
// with `id`/`Remote`) can only come from a C++ QObject — QML itself refuses to
// declare them — so those stay unit-tested in tests/test-device-codegen.js.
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
