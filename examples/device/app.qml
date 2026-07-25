// Rung-5 device-state seam — the USER document (tui-remote.md §3).
//
// Identical to a purely-local app: `import Tui` renders on THIS terminal,
// `import Device` is the seam. The Device types are proxies generated from the
// device's InterfaceDesc and fed over a WebSocket by serve-state.js — but nothing
// here says so. The same file would run locally against a real Device module.
// "The import is the seam."
//
// Run:  qorejs examples/device/remote-state.js host:port examples/device/app.qml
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
