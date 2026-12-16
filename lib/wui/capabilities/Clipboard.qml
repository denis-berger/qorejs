// The browser's clipboard as a document element (plans/wui.md §9.12a).
//
//   Button {
//       text: "Copy log"
//       Clipboard {                              // copies on its PARENT's click
//           text: log.text; copyOnClick: true
//           onCopied: (r) => toast = r.ok ? "copied" : "copy failed: " + r.reason
//       }
//   }
//
// copyOnClick runs navigator.clipboard.writeText INSIDE the browser's click
// handler, with `text` already in the browser (§9.12a rule 8): browsers allow
// a clipboard write only within a fresh click on a focused page (Chrome 156
// too), and a round trip through the device can miss that window. `copied`
// reports every such copy: { ok: true, chars } or { ok: false, error, reason }.
//
// writeText(s) is the method form — a Promise, sent to the browser and back,
// resolving with { chars }. Called from a click handler it works while the
// round trip ends inside the click's activation window (Chrome: ~5 s); on a
// slow link or Safari it fails with reason "needs-gesture" — use copyOnClick.
//
// Needs a secure context (https, or localhost): over plain http the element
// reports permission "unavailable", reason "insecure".
Capability {
    hook: "qore.clipboard"

    property string text
    property bool copyOnClick: false

    // The text travels only when the browser needs it for a click.
    attrs: ({ "data-copy-on-click": copyOnClick, "data-text": copyOnClick ? text : null })

    signal copied(var result)

    function writeText(s) { return _call("writeText", [String(s)]); }

    on_Event: (e) => { if (e && e.name === "copied") copied(e.data); }
}
