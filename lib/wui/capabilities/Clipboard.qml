// The browser's clipboard (docs/wui/README.md, Capability elements).
//
// `copyOnClick` writes `text`, which the browser has already, INSIDE its click handler on the PARENT:
// a write is allowed only within a fresh click on a focused page. `copied` reports every such copy:
// { ok: true, chars } or { ok: false, error, reason }.
//
// writeText(s) goes to the browser and back, a Promise of { chars }. It fails with "needs-gesture" when
// the click it came from is too old by then (Chrome: about 5 s).
Capability {
    hook: "qore.clipboard"

    // Instead of the base element's `text`. The sync reads by name, so it travels as the content of the
    // hidden node, which is what copyOnClick copies.
    property string text
    property bool copyOnClick: false

    attrs: ({ "data-copy-on-click": copyOnClick })

    signal copied(var result)

    function writeText(s) { return _call("writeText", [String(s)]); }

    on_Event: (e) => { if (e && e.name === "copied") copied(e.data); }
}
