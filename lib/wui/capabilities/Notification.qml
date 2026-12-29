// A system notification, shown by the browser (docs/wui/README.md, Capability elements). The Web's
// name: Qt has none in QML.
//
// show(options): a Promise of { tag }, resolved once it is shown. `options` ({ title, body, tag,
// icon }) override the properties. Permission is asked only inside a click: browsers refuse the
// question otherwise (Firefox, Safari) or block the site after a few (Chrome). `requestOnClick` asks
// in the browser's click handler on the PARENT.
//
// `activated` ({ tag }) says that the user clicked one; the browser brings the tab forward, too.
//
// `title` is the base element's property (on the hidden node, a title attribute).
Capability {
    hook: "qore.notification"

    property string body
    property string tag                   // same tag = replaces the shown one
    property string icon                  // an image URL
    property bool requireInteraction: false
    property bool requestOnClick: false

    attrs: ({ "data-body": body || null, "data-tag": tag || null, "data-icon": icon || null,
              "data-require-interaction": requireInteraction, "data-request-on-click": requestOnClick })

    signal activated(var notification)

    function show(options) { return _call("show", [options || {}]); }

    on_Event: (e) => { if (e && e.name === "activated") activated(e.data); }
}
