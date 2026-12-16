// The device half every capability element shares (plans/wui.md §9.12a) — a
// browser-only Web API (the clipboard, later notifications, audio, position)
// as a non-visual element of the document, homed in the browser and mirrored
// in. Not used directly: Clipboard {} and its siblings are built on it, each
// naming its own hook in /_qore/mod/Wui/capabilities.js.
//
// A hidden node (display:none, but `visible` stays true — §9.9b rule 3 drops
// events from a hidden subtree, so one placed in a hidden panel goes quiet).
// Its place in the tree means something: under a Route it exists only for the
// viewers on that route.
//
// Members, by kind (§9.12a rule 3):
//   state    permission  "unknown" | "prompt" | "granted" | "denied" | "unavailable"
//            reason      why: "insecure", "unsupported", "needs-gesture",
//                        "denied", "hidden", "disconnected", a browser error name
//            available   the browser has it, can use it now, and is attached
//   actions  methods returning a Promise (built on _call), settled by the
//            browser's reply; rejected at once when no browser is attached
//            (§9.12a rule 11) with { ok: false, error, reason }.
//
// Broadcast (one document, N browsers): permission is per browser, so it
// stays "unknown" and the reports are ignored; `available` follows whether
// any browser is attached. An action goes to every viewer and resolves on the
// first success; it rejects once every viewer failed (§9.12a rule 14).
import QtQml

Element {
    id: cap
    tag: "span"
    css: ({ display: "none" })
    scripts: ["/_qore/mod/Wui/capabilities.js"]

    readonly property string permission: _shared ? "unknown" : _permission
    readonly property string reason: _viewers === 0 ? "disconnected"
                                   : _shared ? "" : _reason
    readonly property bool available: _viewers > 0 && (_shared || _available)

    // --- internals ---
    property var _page: null
    readonly property int _viewers: _page ? _page.viewers : 0
    readonly property bool _shared: _page ? _page.broadcast : false
    property string _permission: "unknown"
    property string _reason: ""
    property bool _available: false
    property int _seq: 0
    readonly property var _calls: ({})      // seq -> { resolve, reject, failed, last }

    signal _state(var s)                    // browser: { permission, reason, available }
    signal _reply(var r)                    // browser: { seq, ok, value | error, reason }
    signal _event(var e)                    // browser: { name, data } — a subtype handles it

    on_State: (s) => {
        if (!s) return;
        _permission = String(s.permission || "unknown");
        _reason = String(s.reason || "");
        _available = !!s.available;
    }

    on_Reply: (r) => {
        var c = r ? _calls[r.seq] : null;
        if (!c) return;                     // settled already (first success won)
        if (r.ok) {
            delete _calls[r.seq];
            c.resolve(r.value === undefined ? null : r.value);
            return;
        }
        c.failed++;
        c.last = { ok: false, error: String(r.error || "failed"), reason: String(r.reason || "") };
        _settleFailed();
    }

    on_ViewersChanged: _settleFailed()

    // Reject what can no longer succeed: everything when no browser is
    // attached, a call every attached viewer has failed otherwise.
    function _settleFailed() {
        for (var k in _calls) {
            var c = _calls[k];
            if (_viewers === 0) {
                delete _calls[k];
                c.reject({ ok: false, error: "disconnected", reason: "disconnected" });
            } else if (c.failed > 0 && c.failed >= _viewers) {
                delete _calls[k];
                c.reject(c.last);
            }
        }
    }

    // An action: push `action(args)` to the browser hook, settle on its reply.
    function _call(action, args) {
        return new Promise((resolve, reject) => {
            if (_viewers === 0) {
                reject({ ok: false, error: "disconnected", reason: "disconnected" });
                return;
            }
            var seq = ++_seq;
            _calls[seq] = { resolve: resolve, reject: reject, failed: 0, last: null };
            push("call", { seq: seq, action: action, args: args || [] });
        });
    }

    // A Repeater delegate joins the element tree after its own completion.
    Component.onCompleted: Qt.callLater(() => { _page = findPage(); })
}
