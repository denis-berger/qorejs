import QtQml
import Wui
import Device

// The app half of the local Device back: a plain Wui document whose only
// device access is `import Device` — byte-identical to the remote-state
// shape, the relay behind the module is the only difference ("the import is
// the seam"). Driven by test-wui-rung1.sh §14.
Page {
    id: page
    title: "device home"

    property string alarm: "(none)"
    property string callResult: "(pending)"

    H1 { text: "link: " + (Remote.connected ? "connected" : "connecting…") }
    P { text: "desc: " + sys.systemDescription }
    P { text: "cpu: " + sys.cpuTemperature.toFixed(1) + " °C" }
    P { text: "led: " + (sys.ledOn ? "ON" : "off") }
    P { text: "alarm: " + page.alarm }
    P { text: "call: " + page.callResult }
    Button {
        attrs: ({ "data-k": "toggle" })
        text: "Toggle LED"
        onClicked: {
            sys.toggleLed().then(function (v) {
                page.callResult = "toggleLed() -> " + v;
            }).catch(function (e) {
                page.callResult = "toggleLed() failed: " + e.message;
            });
        }
    }

    Devhome {
        id: sys
        onTemperatureAlarm: function (temp) { page.alarm = "ALARM: " + temp.toFixed(0) + "°C" }
    }
}
