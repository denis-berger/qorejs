#!/usr/bin/env qorejs
// BLE beacon, declarative: the LEAdvertisement element of Qore.Bluetooth.
// Manufacturer data (company 0xFFFF, "qore" + a counter) changes every
// second through a plain binding — no update() call; on the legacy 1M PHY
// or extended 1M / 2M / LE Coded (long range).
//
//   qorejs examples/bluetooth-beacon.qml [legacy|1m|2m|coded] [seconds] [tx-dBm]
//
// Qt's advertiser has no PHY, so the element talks to BlueZ D-Bus directly
// (no root). Its type defaults to "peripheral" (connectable) on purpose:
// every update makes BlueZ re-add the set, and a non-connectable one gets a
// new random address each time (a phone would see a new device per second).
// Watch it with `qorejs examples/bluetooth-scan.qml 30000 qore` on another
// host, or nRF Connect (unnamed device, manufacturer data 0xFFFF).
//
// argv is the qorejs global; under qoreml the defaults apply.
import QtQml
import Qore.Bluetooth

QtObject {
    id: root
    property var args: typeof argv === "undefined" ? [] : argv
    property string mode: (args[1] || "coded").toLowerCase()
    property int seconds: parseInt(args[2], 10) || 60
    property var channels: ({ legacy: "", "1m": "1M", "2m": "2M", coded: "Coded" })
    property int counter: 0
    property int updates: 0

    property LEAdvertisement beacon: LEAdvertisement {
        secondaryChannel: root.channels[root.mode] || ""   // "" = legacy advertising
        manufacturerData: ({ 0xffff: [0x71, 0x6f, 0x72, 0x65, root.counter] })   // "qore" + n
        minInterval: 100
        maxInterval: 100
        Component.onCompleted: if (root.args[3] !== undefined) txPower = parseInt(root.args[3], 10)

        onRegisteredChanged: {
            if (registered) {
                console.log("advertising (" + root.mode + ", " + root.seconds + " s) at " + path)
                tick.start()
                stopAfter.start()
            } else {
                console.log("stopped after " + root.updates + " update(s)")
                Qt.exit(0)
            }
        }
        onErrorOccurred: (message) => {
            console.error(message)
            Qt.exit(1)
        }
        onReleased: {
            console.error("BlueZ released the advertisement (adapter off?)")
            Qt.exit(1)
        }
    }

    property Timer tick: Timer {
        id: tick
        interval: 1000
        repeat: true
        onTriggered: {
            root.counter = (root.counter + 1) & 0xff
            root.updates++
        }
    }

    property Timer stopAfter: Timer {
        id: stopAfter
        interval: root.seconds * 1000
        onTriggered: {
            tick.stop()
            root.beacon.active = false
        }
    }

    // Activate once the event loop runs (host-portable; see qml-import-js.qml).
    property Timer kick: Timer {
        interval: 0
        running: true
        onTriggered: {
            if (!root.channels.hasOwnProperty(root.mode)) {
                console.error("usage: bluetooth-beacon.qml [legacy|1m|2m|coded] [seconds] [tx-dBm]")
                Qt.exit(1)
                return
            }
            root.beacon.active = true
        }
    }
}
