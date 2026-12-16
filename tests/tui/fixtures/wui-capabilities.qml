// Capability elements (plans/wui.md §9.12a), driven by wui-dom-check.js caps
// against a fake navigator: a click-bound Clipboard inside its button, a
// method-form one whose Promise settles, fails or is cut off by a drop, and
// the state each reports (permission / reason / available).
import QtQml
import Wui

Page {
    id: page
    title: "caps"
    property var lines: []
    function note(s) { lines = lines.concat([s]); }

    Button {
        attrs: ({ "data-k": "copy" })
        text: "copy"
        Clipboard {
            id: bound
            text: "hello"
            copyOnClick: true
            onCopied: (r) => page.note("copied " + JSON.stringify(r))
        }
    }

    Clipboard {
        id: clip
        // every change of the device-side view, in order
        property string view: permission + "/" + reason + "/" + available
        onViewChanged: page.note("view " + view)
    }
    Button {
        attrs: ({ "data-k": "write" })
        text: "write"
        onClicked: clip.writeText("abc").then(
            (v) => page.note("write ok " + JSON.stringify(v)),
            (e) => page.note("write err " + JSON.stringify(e)))
    }

    P { attrs: ({ "data-k": "view" }); text: clip.view }
    Pre { attrs: ({ "data-k": "log" }); text: page.lines.join("\n") }
}
