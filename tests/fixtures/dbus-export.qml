// Declarative QML face of the D-Bus service-side export, loaded by
// tests/test-dbus-export.js via Qt.createComponent. Registers at
// /io/qorejs/ExportTest/decl on the session bus (io.qorejs.ExportTest must
// already be registered by the test).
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
