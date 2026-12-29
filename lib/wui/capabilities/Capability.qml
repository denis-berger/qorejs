// What every capability element shares: a browser-only Web API as a hidden element of the document
// (docs/wui/README.md, Capability elements). Not used directly; each one built on it names its hook
// in web/capabilities.js.
//
// The node is display:none, but `visible` stays true: events from a hidden subtree are dropped, so
// one that is placed in a hidden panel goes quiet.
//
// `permission`, `reason` and `available` are what the browser reports. An action is a method that
// returns the Promise of _call(), which the browser's reply settles.
//
// On a broadcast page permission belongs to each browser: it stays "unknown", the reports are
// ignored, and `available` says whether any browser has the element. A call inside an event handler
// goes to the browser that sent the event, any other one to every viewer: it resolves with the first
// success and rejects when all of them failed. With _stateElement (PositionSource: one position from
// N phones means nothing) the element is refused there, and no browser is asked.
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

    // Rejects what can no longer succeed: everything when no browser is attached, a call to one
    // browser that failed or left, a call that every attached viewer has failed.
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

    // An action: pushes `action(args)` to the browser hook, settled by its reply.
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
