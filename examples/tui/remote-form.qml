import QtQml
import Tui

// Remote device form — the INPUT half of the remote seam, next to
// remote-dashboard.qml's read-only half. Every keystroke, chord and focus move
// here has to survive the round trip, which is what makes it a seam test rather
// than a widget demo:
//
//   on the device:   qorejs --serve examples/tui/remote-form.qml
//   from a laptop:   qorejs --remote-ui device-host:4242
//
//   or just run it locally:   qorejs examples/tui/remote-form.qml
//
// What to exercise once connected:
//   Tab / Shift-Tab   cycle the focus ring (field -> field -> checkbox -> list -> buttons)
//   arrows            move the list selection; move the cursor inside a field
//   Ctrl-A/E/B/F      readline motion inside a field
//   Ctrl-W / Ctrl-U   delete previous word / kill to start of line
//   Space / Enter     toggle the checkbox, press the focused button
//   Esc               end the session
//
// `focus: true` means "part of the focus ring" (focusable) — NOT "focused now",
// which is `activeFocus`. A widget without it is unreachable by Tab; that is the
// single most common reason a form feels dead.
//
// Dual-mode quit, like remote-dashboard.qml: when served, `ttyDevice` is set, so
// quitting emits `done` and lets the --serve host tear this session down and wait
// for the next client. It must NOT call Qt.quit() — that would kill the host for
// every client. Standalone it just exits the process.
//
// Esc quits rather than 'q': a focused Input would eat the 'q'.

Screen {
    id: root
    signal done()

    property bool served: ttyDevice !== null
    property string status: "Tab moves focus · Esc quits"

    // The "settings" this form edits — applied on Save, restored on Reset.
    property string savedHost: "rpi-cm4"
    property string savedPort: "4242"
    property bool   savedDhcp: true
    property int    savedMode: 0

    readonly property var modes: ["balanced", "performance", "power-save"]

    function apply() {
        root.savedHost = hostField.text
        root.savedPort = portField.text
        root.savedDhcp = dhcpBox.checked
        root.savedMode = modeList.currentIndex
        root.status = "saved: " + root.savedHost + ":" + root.savedPort +
                      " dhcp=" + root.savedDhcp + " mode=" + root.modes[root.savedMode]
    }

    function reset() {
        hostField.text = root.savedHost
        portField.text = root.savedPort
        dhcpBox.checked = root.savedDhcp
        modeList.currentIndex = root.savedMode
        root.status = "reset to the last saved values"
    }

    function quit() {
        if (root.served) root.done()      // let the --serve host tear us down
        else Qt.exit(0)                   // standalone: end the single process
    }

    onKeyPressed: (key, text) => { if (key === Key.Escape) root.quit() }
    onInterrupted: root.quit()

    Component.onCompleted: root.reset()

    Vbox {
        Tui.fillWidth: true
        Tui.fillHeight: true
        padding: 1
        spacing: 1

        // `markup` compiles BBCode to text + spans on assignment (Layer 2).
        Label { markup: "[b]DEVICE SETTINGS[/]  (" +
                        (root.served ? "served" : "local") + ")" }

        Hbox {
            spacing: 1
            Label { text: "hostname:" }
            Input {
                id: hostField
                focus: true
                Tui.fillWidth: true
                placeholderText: "hostname"
            }
        }

        Hbox {
            spacing: 1
            Label { text: "    port:" }
            Input {
                id: portField
                focus: true
                Tui.fillWidth: true
                maximumLength: 5
                placeholderText: "port"
            }
        }

        Checkbox {
            id: dhcpBox
            focus: true
            text: "DHCP"
            onCheckedChanged: root.status = "dhcp " + (checked ? "on" : "off")
        }

        Label { text: "power mode (arrows):" }
        SelectionList {
            id: modeList
            focus: true
            model: root.modes
            onCurrentIndexChanged: root.status = "mode row: " + root.modes[currentIndex]
        }

        Hbox {
            spacing: 2
            Button { focus: true; text: "Save";  onClicked: root.apply() }
            Button { focus: true; text: "Reset"; onClicked: root.reset() }
        }

        // Live echo of the edit buffer — proves each keystroke reached the
        // device and the repaint came back.
        Label { text: "editing: " + hostField.text + ":" + portField.text }
        Label { text: root.status }
    }
}
