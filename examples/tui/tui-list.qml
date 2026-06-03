import QtQml 2.15
import Tui 1.0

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
