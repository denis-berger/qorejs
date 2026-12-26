import QtQml
import Tui

Screen {
    Vbox {
        padding: 1

        Label { text: "Pick a fruit (Up/Down, Enter to select):" }

        List {
            id: picker
            model: ["Apple", "Banana", "Cherry", "Date", "Elderberry",
                    "Fig", "Grape", "Honeydew"]
            focus: true
            onAccepted: result.text = "You chose: " + currentItem
        }

        Label { id: result; text: "" }
    }
}
