import QtQml
import Tui

// RadioSet: a group of mutually-exclusive choices. Arrow keys move between
// options (each is focusable); Space/Enter selects. Exactly one stays checked.

Screen {
    Vbox {
        padding: 1
        spacing: 1

        Label { text: "Choose a colour (Up/Down, Space to select):"; fg: 0x00FF00 }

        RadioSet {
            id: colours
            focus: true
            spacing: 0
            onChanged: chosen.text = "Selected: " + currentValue + " (index " + currentIndex + ")"

            RadioButton { text: "Red" }
            RadioButton { text: "Green" }
            RadioButton { text: "Blue" }
        }

        Label { id: chosen; text: "Selected: " + colours.currentValue; fg: 0x888888 }
        Label { text: "press Ctrl-C to quit"; fg: 0x888888 }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 15000; running: true; onTriggered: Qt.quit() }
}
