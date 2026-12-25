// Device for test-rung5-robust.sh: values that cannot be sent, and a policy
// that is only the `_authorize` hook (no `_acl`).
import QtQml

QtObject {
    id: root
    objectName: "Robust"

    property int open: 1
    property int closed: 2                  // the hook: admin only
    property var loose: 0                   // may turn into something without a JSON form
    property int after: 0

    signal note(var what)

    function ping() { return "pong" }
    property var _timer: Timer {}
    function getObject() { return _timer }  // no JSON form
    function reboot() { return "rebooting" }        // the hook: admin only
    function touch() { open++; closed++; return "touched" }
    function tie() {                        // a circular value, then a good one
        var o = {}; o.self = o;
        loose = o; after++;
        note(o); note("fine");
        return "tied";
    }

    function _authorize(role, verb, name) {
        if (name === "after") throw new Error("hook bug");
        return role === "admin" || (name !== "closed" && name !== "reboot");
    }
}
