// Shows device.qml, from another computer:
//
//   qorejs --remote-state host:port examples/device/app.qml
//
// `import Device` is all it knows of it: a module that is generated from the device, or one of
// one's own with the same types (local/Device).
import QtQml
import Tui
import Device

Screen {
    id: root

    SystemInfo {
        id: sys
        onTemperatureAlarm: function(t) {
            root.lastAlarm = "ALARM: " + t.toFixed(0) + "°C"
        }
    }

    property string lastAlarm: "(none)"
    property string ledResult: ""

    Vbox {
        padding: 1

        Label { markup: "[b][fg=#5fd7ff]Device[/] — rung-5 remote state[/]" }
        Label { text: "link: " + (Remote.connected ? "connected" : "connecting…") }
        Label { text: "" }
        Label { text: "desc: " + sys.systemDescription + "  (" + sys.model + ")" }
        Label { text: "cpu:  " + sys.cpuTemperature.toFixed(1) + " °C" }
        Label { text: "led:  " + (sys.ledOn ? "ON" : "off") }
        Label { text: "alarm: " + root.lastAlarm }
        Label { text: root.ledResult }
        Label { text: "" }

        Button {
            text: "Toggle LED"
            focus: true
            onClicked: {
                sys.toggleLed().then(function (v) {
                    root.ledResult = "toggleLed() -> " + v
                }).catch(function (e) {
                    root.ledResult = "toggleLed() failed: " + e.message
                })
            }
        }
        Label { text: "" }
        Label { text: "Tab/Enter toggles · 'q' or Ctrl-C quits"; fg: 0x888888 }
    }

    onInterrupted: Qt.quit()
    onKeyPressed: function(key, text) { if (text === "q") Qt.quit() }
}
