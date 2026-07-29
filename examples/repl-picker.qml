import QtQml
import Tui

// A modal launched from the `qorejs -i` prompt:
//
//     $ qorejs -i
//     > tui.open("examples/repl-picker.qml", { items: ["one", "two"] })
//         .then(function (r) { console.log("picked " + r) })
//
// The prompt disappears, this document takes the whole terminal, and the
// promise resolves with the selection when it emits `done`.
//
// The contract (same as examples/dialog.qml, which does this from a script):
//   - declare `signal done(var result)` and emit it EXACTLY ONCE, funnelling
//     every close path through one emitter;
//   - NEVER call Qt.quit() — that ends the REPL process, not the modal.
//
// Because there is one engine, the document sees whatever you built at the
// prompt: pass live objects straight through `props`.
Item {
    id: root
    // The modal is adopted as a child of the host's root, so it must claim the
    // space itself — without this the List's fillHeight has nothing to fill and
    // the rows never render.
    Tui.fillWidth: true
    Tui.fillHeight: true

    // Overridable via the props argument of tui.open().
    property var    items: ["alpha", "bravo", "charlie", "delta"]
    property string title: "Pick one"

    signal done(var result)

    // The single close funnel — Enter and Esc both land here, and it fires at
    // most once however the modal is dismissed.
    property bool _finished: false
    function finish(result) {
        if (root._finished)
            return;
        root._finished = true;
        root.done(result);
    }

    Label { markup: "[b]" + root.title + "[/]" }
    Label { text: "" }

    List {
        id: list
        Tui.fillHeight: true
        model: root.items
        focus: true
        // List consumes Enter and re-emits it as accepted(); it never bubbles.
        onAccepted: root.finish(root.items[list.currentIndex])
    }

    Label { text: "" }
    Label { text: "Enter select   Esc cancel" }

    // Unhandled keys bubble from the focused List up to here, so the List keeps
    // its own Up/Down navigation and this only adds the cancel key.
    onKeyPressed: function (key, text) {
        if (key === Key.Escape) {
            root.finish(null);
            root.acceptKey();
        }
    }
}
