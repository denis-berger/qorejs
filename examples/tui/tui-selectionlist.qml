import QtQml
import Tui

// Multi-select list: move the cursor with Up/Down, Space toggles a row's
// checkbox. `selectedItems` reflects every checked row.

Screen {
    // QStringList from a Q_PROPERTY is not a JS Array (V4) — build the string
    // by length/indexing rather than Array.prototype.join.
    function joinItems(items) {
        var s = "";
        for (var i = 0; i < items.length; ++i) s += (i ? ", " : "") + items[i];
        return s;
    }

    Vbox {
        padding: 1
        spacing: 1

        Label { text: "Pick toppings (Up/Down, Space to toggle):"; fg: 0x00FF00 }

        SelectionList {
            id: toppings
            focus: true
            model: ["Cheese", "Mushroom", "Onion", "Pepperoni", "Olives", "Basil"]
            onSelectionChanged: chosen.text = "Chosen: " + joinItems(selectedItems)
        }

        Label { id: chosen; text: "Chosen: "; fg: 0x888888 }
        Label { text: "press Ctrl-C to quit"; fg: 0x888888 }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 15000; running: true; onTriggered: Qt.quit() }
}
