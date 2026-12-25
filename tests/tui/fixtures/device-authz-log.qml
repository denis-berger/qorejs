// A device that emits a log record on a timer (category "qml" — a bare QML
// console call, quirk #35), for the per-peer log-grant test
// (plans/021-remote-authz.md §4.4). The grant is deployment-side (QOREJS_REMOTE_ACL),
// so this document carries no `_acl`; the host is authz-configured by the ACL
// file alone.
import QtQml
import Log

QtObject {
    objectName: "AuthzLog"
    property string status: "ok"
    function ping() { return "pong" }

    // A heartbeat record every 200 ms — category "qml". A peer whose grant
    // allows "qml" (or "*") receives these; one whose grant is empty does not,
    // regardless of the logfilter it sends.
    //
    // The second record is for the glob-escaping case: a grant of "dev.net" must
    // NOT cover the category "devXnet". The `.` in a grant glob is a literal, so
    // a peer subscribing to "devXnet" under that grant is clamped off.
    property var _tick: Timer {
        interval: 200; running: true; repeat: true
        onTriggered: {
            console.warn("authz-log heartbeat");
            Log.get("devXnet").wrn("authz-log near-miss");
        }
    }
}
