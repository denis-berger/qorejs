// A device that writes to its log all the time, in the category "qml" (plans/021-remote-authz.md
// §4.4). Who may see it is in QOREJS_REMOTE_ACL, not here.
import QtQml
import Log

QtObject {
    objectName: "AuthzLog"
    property string status: "ok"
    function ping() { return "pong" }

    // "devXnet" is for somebody who may see "dev.net": the dot is only a dot.
    property var _tick: Timer {
        interval: 200; running: true; repeat: true
        onTriggered: {
            console.warn("authz-log heartbeat");
            Log.get("devXnet").wrn("authz-log near-miss");
        }
    }
}
