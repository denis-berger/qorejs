import QtQml
import Tui

// A modal for the prompt of `qorejs -i`:
//
//     > tui.open("examples/repl-picker.qml", { items: ["one", "two"] })
//         .then(function (r) { console.log("picked " + r) })
//
// It has the whole terminal until it emits `done`, once, whichever way it ends. It never calls
// Qt.quit(), which would end the REPL. There is one engine: `props` can have any object.
Item {
    id: root
    // Without this the list has no room.
    Tui.fillWidth: true
    Tui.fillHeight: true

    property var    items: ["alpha", "bravo", "charlie", "delta"]
    property string title: "Pick one"

    signal done(var result)

    // For Enter and Esc.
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
        onAccepted: root.finish(root.items[list.currentIndex])
    }

    Label { text: "" }
    Label { text: "Enter select   Esc cancel" }

    // What the List does not take.
    onKeyPressed: function (key, text) {
        if (key === Key.Escape) {
            root.finish(null);
            root.acceptKey();
        }
    }
}
