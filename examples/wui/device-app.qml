import QtQml
import Wui
import Device

// One app, three homes (plans/wui-local-home.md §2/§7): a Wui document whose
// only device access is `import Device`. Which relay sits behind the module is
// a deployment choice, never a code change:
//
//   device-hosted web — the engine on the device, one session per browser tab:
//     qorejs --serve-web examples/wui/device-app.qml --device examples/device/device.qml
//
//   phone-local (WebAssembly) — the engine in the browser, state over the seam:
//     QOREJS_ALLOW_ORIGIN=http://localhost:8000 \
//       qorejs --serve-state examples/device/device.qml 127.0.0.1:4242
//     python3 -m http.server -d build-wasm 8000
//     open http://localhost:8000/wui-wasm.html?app=remote&ws=127.0.0.1:4242
//
// `SystemInfo` is the proxy type generated from examples/device/device.qml
// (its objectName).
Page {
    id: page
    title: "device home"

    property string alarm: "(none)"
    property string callResult: "(none yet)"

    H1 { text: "link: " + (Remote.connected ? "connected" : "connecting…") }
    P { text: "desc: " + sys.systemDescription }
    P { text: "model: " + sys.model }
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

    SystemInfo {
        id: sys
        onTemperatureAlarm: function (temp) { page.alarm = "ALARM: " + temp.toFixed(0) + " °C" }
    }

    // Device.Remote never redials on its own — the document decides. This
    // one keeps trying while the link is down (a no-op in the device-hosted
    // home, whose local Remote is always connected).
    Timer {
        interval: 3000
        repeat: true
        running: !Remote.connected
        onTriggered: Remote.reconnect()
    }
}
