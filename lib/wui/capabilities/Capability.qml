// The device half every capability element shares (plans/020-wui.md §9.12a) — a
// browser-only Web API (the clipboard, notifications, sound, position) as a
// non-visual element of the document, homed in the browser and mirrored in.
// Not used directly: Clipboard {}, Notification {}, SoundEffect {},
// PositionSource {} are built on it, each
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
// any browser is attached. An action called inside an event handler (a
// button's onClicked) goes to the browser that sent the event; called
// outside one (a Timer, a device signal) it goes to every viewer, resolves on
// the first success and rejects once every viewer failed (§9.12a rule 14).
// "Viewer" is one whose view has this element: with `Router.perViewer`, one in
// a Route is not there for everybody. For the others it is "disconnected".
// Per connection there is one browser and both are the same. A state element
// (PositionSource: one position from N phones means nothing) sets
// _stateElement and is refused on a broadcast page: permission "unavailable",
// reason "broadcast", actions rejected — and the browser is never asked.
import QtQml

Element {
    id: cap
    tag: "span"
    css: ({ display: "none" })
    scripts: ["/_qore/mod/Wui/capabilities.js"]

    readonly property string permission: _refused ? "unavailable" : _shared ? "unknown" : _permission
    readonly property string reason: _viewers === 0 ? "disconnected"
                                   : _refused ? "broadcast" : _shared ? "" : _reason
    readonly property bool available: _viewers > 0 && !_refused && (_shared || _available)

    // --- internals ---
    property var _page: null
    property int _viewers: 0                // those that have this element
    readonly property bool _shared: _page ? _page.broadcast : false
    property bool _stateElement: false
    readonly property bool _refused: _shared && _stateElement
    property string _permission: "unknown"
    property string _reason: ""
    property bool _available: false
    property int _seq: 0
    readonly property var _calls: ({})      // seq -> { resolve, reject, to, failed, last }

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

    Connections {
        target: cap._page
        function onViewersChanged() { cap._recount(); }
    }

    function _recount() {
        _viewers = _page ? _page.viewersOf(cap) : 0;
        _settleFailed();
    }

    // Reject what can no longer succeed: everything when no browser is
    // attached, a call sent to one browser that failed or left, a call every
    // attached viewer has failed.
    function _settleFailed() {
        for (var k in _calls) {
            var c = _calls[k];
            if (_viewers === 0 || (c.to && !_page.hasViewer(c.to, cap))) {
                delete _calls[k];
                c.reject({ ok: false, error: "disconnected", reason: "disconnected" });
            } else if (c.failed > 0 && (c.to || c.failed >= _viewers)) {
                delete _calls[k];
                c.reject(c.last);
            }
        }
    }

    // Gone with its Route or row: nobody is left to hear a reply.
    Component.onDestruction: { _viewers = 0; _settleFailed(); }

    // An action: push `action(args)` to the browser hook, settle on its reply.
    // Inside an event handler on a broadcast page: to the acting browser only.
    function _call(action, args) {
        return new Promise((resolve, reject) => {
            var to = _shared ? _page.actingViewer() : 0;
            if (_viewers === 0 || _refused || (to && !_page.hasViewer(to, cap))) {
                var why = _refused ? "broadcast" : "disconnected";
                reject({ ok: false, error: why, reason: why });
                return;
            }
            var seq = ++_seq;
            _calls[seq] = { resolve: resolve, reject: reject, to: to, failed: 0, last: null };
            push("call", { seq: seq, action: action, args: args || [] }, to);
        });
    }

    // A Repeater delegate joins the element tree after its own completion.
    Component.onCompleted: Qt.callLater(() => { _page = findPage(); _recount(); })
}
