import QtQml
import Wui
import Device

// One app, three homes (plans/027-wui-local-home.md §2/§7): a Wui document whose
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

    // Link status from Device.Remote (a fixed "connected" / "local" in the
    // device-hosted home). The dot blinks while the link is down.
    property bool blink: true
    property real now: Date.now()
    readonly property var stateLabel: ({
        connecting: "connecting…", connected: "connected", reconnecting: "reconnecting…",
        offline: "offline", stale: "device changed — restart the app"
    })
    readonly property string linkDetail: {
        var parts = [Remote.transport.toUpperCase()];
        if (Remote.endpoint) parts.push(Remote.endpoint);
        if (Remote.link.mtu) parts.push("mtu " + Remote.link.mtu);
        if (Remote.link.phy) parts.push("PHY " + Remote.link.phy);
        return parts.join(" · ");
    }
    readonly property string downDetail: {
        if (Remote.connected) return "";
        var s = Math.max(0, Math.round((page.now - Remote.since) / 1000));
        var parts = ["for " + s + " s"];
        if (Remote.attempts) parts.push("attempt " + Remote.attempts);
        if (Remote.lastError) parts.push(Remote.lastError);
        return parts.join(" · ");
    }
    H1 { text: "link: " + (page.stateLabel[Remote.state] || Remote.state) }
    P {
        Span {
            attrs: ({ style: "color:" + (Remote.connected ? "#2e7d32"
                                         : Remote.state === "stale" ? "#c62828" : "#ef6c00") })
            text: Remote.connected || page.blink ? "●" : "○"
        }
        Span { text: " " + page.linkDetail }
    }
    P { visible: !Remote.connected; Small { text: page.downDetail } }
    // BLE only: ask the device to move the link to another PHY.
    property string phyResult: ""
    property string phyWant: "2m"
    P {
        visible: Remote.transport === "ble" && Remote.connected
        Span { text: "PHY: " }
        Select {
            attrs: ({ "data-k": "phy" })
            value: page.phyWant
            onValueChanged: page.phyWant = value
            Option { value: "1m"; text: "1M" }
            Option { value: "2m"; text: "2M" }
            Option { value: "coded"; text: "Coded" }
            Option { value: "coded/s8"; text: "Coded S8" }
        }
        Button {
            text: "Set"
            onClicked: {
                page.phyResult = "asking…";
                Remote.requestPhy(page.phyWant).then(function (r) {
                    page.phyResult = "→ " + (r.tx === r.rx ? r.tx : r.tx + "/" + r.rx);
                }).catch(function (e) { page.phyResult = "failed: " + e.message; });
            }
        }
        Span { text: " " + page.phyResult }
    }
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

    // Device.Remote redials only when asked: this app wants it to keep
    // trying while the link is down (a no-op in the device-hosted home).
    Binding { target: Remote; property: "autoReconnect"; value: true }
    Timer {
        interval: 500
        repeat: true
        running: !Remote.connected
        onTriggered: { page.blink = !page.blink; page.now = Date.now(); }
    }
}
