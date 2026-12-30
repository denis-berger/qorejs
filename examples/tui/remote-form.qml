import QtQml
import Tui

// A form on another computer: every key goes there and the picture comes back.
//
//   on the device:   qorejs --serve examples/tui/remote-form.qml
//   from a laptop:   qorejs --remote-ui device-host:4242
//   or here:         qorejs examples/tui/remote-form.qml
//
//   Tab / Shift-Tab   to the next field, checkbox, list or button
//   arrows            select in the list, move the cursor in a field
//   Ctrl-A/E/B/F      move in a field; Ctrl-W and Ctrl-U delete
//   Space / Enter     toggle the checkbox, press a button
//   Esc               end (no letter: a field would take it)
//
// `focus: true` says that an item can have the focus; without it Tab does not get there.
// `activeFocus` says that it has it.

Screen {
    id: root
    signal done()

    property bool served: ttyDevice !== null
    property string status: "Tab moves focus · Esc quits"

    // What Save sets and Reset brings back.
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

        // `markup` is BBCode.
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

        // What has arrived on the device.
        Label { text: "editing: " + hostField.text + ":" + portField.text }
        Label { text: root.status }
    }
}
