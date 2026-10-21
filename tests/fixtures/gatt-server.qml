// Fixture for tests/test-gatt-server.js: a GattServer tree declared in QML,
// on the session bus (no BlueZ there — the test drives it with gdbus).
import QtQml
import Qore.Bluetooth

GattServer {
    id: server
    bus: "session"
    property var writes: []
    property var events: []
    property GattCharacteristic counter: counter

    onConnectionChanged: (address, connected) => events.push(address + "=" + connected)

    GattService {
        uuid: "fff0"
        GattCharacteristic {                         // char0: default read / store
            id: counter
            uuid: "fff1"
            flags: ["read", "write", "notify"]
            value: "hello"
            onWriteRequested: (request) => server.writes.push(
                [request.offset, Array.from(new Uint8Array(request.value)), request.type,
                 request.address].join(" "))
            GattDescriptor { uuid: "2901"; value: "a counter" }
        }
        GattCharacteristic {                         // char1: deferred read
            uuid: "fff2"
            flags: ["read"]
            onReadRequested: (request) => {
                request.defer()
                later.pending = request
                later.start()
            }
        }
        GattCharacteristic {                         // char2: sync answers
            uuid: "0000fff3-0000-1000-8000-00805f9b34fb"
            flags: ["read", "write"]
            onReadRequested: (request) => request.resolve("sync")
            onWriteRequested: (request) => request.reject("NotPermitted", "read-only today")
        }
    }
    GattService {
        uuid: "180a"
        primary: false
    }

    property Timer later: Timer {
        property var pending
        interval: 30
        onTriggered: pending.resolve([1, 2, 3, 4])
    }
}
