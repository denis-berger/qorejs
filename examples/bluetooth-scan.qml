#!/usr/bin/env qorejs
// BLE observer, declarative: the QML door of Qore.Bluetooth
// (`import Qore.Bluetooth`). Prints every nearby device with RSSI and
// manufacturer data, and decodes the qorejs beacon ("qore" + counter under
// company 0xFFFF) from bluetooth-beacon.qml / bluetooth-beacon.js.
//
//   qorejs examples/bluetooth-scan.qml [scan-ms] [qore]
//
// `qore` prints only qorejs beacons — run it beside
// `qorejs examples/bluetooth-beacon.qml coded` on a second adapter or host to
// watch the counter move over LE Coded. Coded RX needs nothing here: the
// kernel scans 1M + Coded when the adapter has LECODEDRX selected
// (`btmgmt phy`, default where supported); the PHY of a report is not
// visible above HCI.
//
// Discovery reports CHANGES (deviceUpdated when payload or RSSI moves), and
// start() first replays devices BlueZ has cached, with rssi 0.
import QtQml
import Qore.Bluetooth

QtObject {
    id: root
    property int scanMs: parseInt(argv[1], 10) || 10000
    property bool qoreOnly: argv[2] === "qore"
    property var seen: ({})

    // "qore" + n under company 0xFFFF (key: the company id in decimal).
    function qoreCounter(device) {
        var hex = device.manufacturerData()["65535"]
        if (!hex || hex.length !== 10 || hex.slice(0, 8) !== "716f7265") return -1
        return parseInt(hex.slice(8), 16)
    }

    function report(device, tag) {
        root.seen[device.address || device.deviceUuid] = true
        var n = qoreCounter(device)
        if (root.qoreOnly && n < 0) return
        var line = tag + "  " + (device.name || "(anon)") + "  " +
                   (device.address || device.deviceUuid) + "  rssi " + device.rssi
        if (n >= 0) {
            line += "  qore beacon, counter " + n
        } else {
            var md = device.manufacturerData()
            for (var id in md) line += "  mfg[" + id + "]=0x" + md[id]
        }
        console.log(line)
    }

    property BluetoothDeviceDiscoveryAgent agent: BluetoothDeviceDiscoveryAgent {
        onDeviceFound: (device) => root.report(device, "found ")
        onDeviceUpdated: (device, fields) => root.report(device, "update")
        onFinished: {
            console.log("--- " + Object.keys(root.seen).length + " device(s) in " +
                        root.scanMs + " ms")
            Qt.exit(0)
        }
        onErrorOccurred: (error) => {
            console.error("scan failed: " + root.agent.errorString())
            Qt.exit(1)
        }
    }

    // Start once the event loop runs (host-portable; see qml-import-js.qml).
    property Timer kick: Timer {
        interval: 0
        running: true
        onTriggered: {
            root.agent.setLowEnergyDiscoveryTimeout(root.scanMs)
            root.agent.start(root.agent.LowEnergyMethod)
        }
    }
}
