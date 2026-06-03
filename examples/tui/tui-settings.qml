import QtQml 2.15
import Tui 1.0

// Settings panel — Checkbox toggles with live state display.

Screen {
    id: root

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 2

        Label { text: "Settings"; fg: 0x00CC00 }
        Label { text: "" }

        Checkbox { id: darkMode;      text: "Dark Mode";      focus: true }
        Checkbox { id: notifications; text: "Notifications";  focus: true }
        Checkbox { id: autoSave;      text: "Auto-save";      focus: true }
        Checkbox { id: verbose;       text: "Verbose output"; focus: true }

        Label { text: "" }

        Label {
            Tui.fillWidth: true
            fg: 0xCCCCCC
            text: {
                var parts = [];
                if (darkMode.checked) parts.push("dark");
                if (notifications.checked) parts.push("notif");
                if (autoSave.checked) parts.push("autosave");
                if (verbose.checked) parts.push("verbose");
                return "Active: " + (parts.length > 0 ? parts.join(", ") : "(none)");
            }
        }

        Label { text: "" }

        Label {
            Tui.fillWidth: true
            fg: 0x888888
            text: "Space/Enter to toggle | Tab to navigate | Ctrl-C to quit"
        }
    }

    onInterrupted: Qt.quit()
    Timer { interval: 120000; running: true; onTriggered: Qt.quit() }
}
