#!/usr/bin/env qorejs
// A BLE device with a service fff0, by the elements GattServer, LEAdvertisement and PairingAgent.
// bluetooth-peripheral.js is the same in JavaScript. No root.
//
//   fff1  read, notify   a counter, once a second while somebody listens (a change of `value` is
//                        the notification); takes what is written to fff2
//   fff2  write          logged, and copied to fff1
//   fff3  read (secure)  only after pairing with a passkey. With "secure" this shows the passkey
//                        to type on the phone
//
//   qorejs examples/bluetooth-peripheral.qml [seconds] [secure]
//
// Both sides keep the pairing: forget it on the phone and with bluetoothctl remove <address>.
import QtQml
import Qore.Bluetooth

QtObject {
    id: root
    property var args: typeof argv === "undefined" ? [] : argv.slice(1)
    property bool secure: args.indexOf("secure") !== -1
    property int seconds: parseInt(args.filter((a) => a !== "secure")[0], 10) || 300
    property int counter: 0
    property bool stopping: false

    property GattServer server: GattServer {
        onConnectionChanged: (address, connected) =>
            console.log((connected ? "connected: " : "disconnected: ") + address)
        onErrorOccurred: (message) => root.fail(message)

        GattService {
            uuid: "fff0"
            GattCharacteristic {
                id: counterChar
                uuid: "fff1"
                flags: ["read", "notify"]
                value: [root.counter]
                onReadRequested: (request) =>
                    console.log("read fff1 by " + (request.address || "?") + " -> " + root.counter)
                onNotifyingChanged: console.log(notifying ? "central subscribed to fff1"
                                                          : "central unsubscribed from fff1")
                GattDescriptor { uuid: "2901"; value: "qorejs counter" }
            }
            GattCharacteristic {
                uuid: "fff2"
                flags: ["write", "write-without-response"]
                onWriteRequested: (request) => {
                    const bytes = Array.from(new Uint8Array(request.value))
                    console.log("write fff2 (" + (request.type || "request") + "): " +
                                bytes.map((b) => (b < 16 ? "0" : "") + b.toString(16)).join(" "))
                    if (bytes.length)
                        root.counter = bytes[0]
                }
            }
            GattCharacteristic {
                uuid: "fff3"
                flags: ["encrypt-authenticated-read"]
                value: "bonded"
                onReadRequested: (request) => console.log("secure read of fff3 by " + request.address)
            }
        }
    }

    // Without a secondaryChannel there is room for the name.
    property LEAdvertisement adv: LEAdvertisement {
        serviceUuids: ["fff0"]
        localName: "qorejs"
        discoverable: true
        onErrorOccurred: (message) => root.fail(message)
    }

    // This side shows the passkey, the phone types it.
    property PairingAgent agent: PairingAgent {
        capability: "DisplayOnly"
        defaultAgent: true
        onPasskeyDisplayed: (address, passkey, entered) => {
            if (entered === 0)
                console.log("PAIRING " + address + ": enter passkey " +
                            ("00000" + passkey).slice(-6) + " on the phone")
        }
        onAuthorizationRequested: (request) => request.resolve(true)
        onServiceAuthorizationRequested: (request) => request.resolve(true)
        onCanceled: console.log("pairing canceled")
        onErrorOccurred: (message) => root.fail(message)
    }

    property Timer tick: Timer {
        interval: 1000
        repeat: true
        running: counterChar.notifying
        onTriggered: root.counter = (root.counter + 1) & 0xff
    }

    function fail(message) {
        console.error(message)
        Qt.exit(1)
    }

    // Not before BlueZ has let go of everything.
    function stop() {
        stopping = true
        server.active = false
        adv.active = false
        agent.active = false
    }
    property bool allDown: !server.registered && !adv.registered && !agent.registered
    onAllDownChanged: if (stopping && allDown) Qt.exit(0)

    property Timer stopAfter: Timer {
        interval: root.seconds * 1000
        onTriggered: root.stop()
    }

    // The agent first, for a phone that pairs at once.
    property Timer kick: Timer {
        interval: 0
        running: true
        onTriggered: {
            if (root.secure)
                root.agent.active = true
            root.server.active = true
            root.adv.active = true
            stopAfter.start()
            console.log("serving fff0 as \"qorejs\" for " + root.seconds + " s" +
                        (root.secure ? " (this host pairs: passkey printed here)" : ""))
        }
    }
}
