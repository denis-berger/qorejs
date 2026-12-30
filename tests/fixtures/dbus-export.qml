// For tests/test-dbus-export.js, which has the name on the bus already.
import Qore.DBus

DBusConnection {
    id: root
    bus: "session"

    // The test's createObject handle is THIS connection; expose the object
    // so the driver can reach its registered state and unregister().
    property alias exported: declObj

    DBusObject {
        id: declObj
        path: "/io/qorejs/ExportTest/decl"
        interfaceName: "io.qorejs.ExportTest"

        DBusMethod {
            name: "Hello"
            inSignature: "s"
            outSignature: "s"
            call: function(who) { return "hello " + who }
        }
    }
}
