// A system notification, shown by the browser (plans/020-wui.md §9.12a). The Web
// name: Qt has no QML counterpart.
//
//   Button {
//       text: "Enable alerts"
//       Notification {                           // asks on its PARENT's click
//           id: alert
//           requestOnClick: true
//           title: "Load alarm"; body: "load " + load.toFixed(2); tag: "load"
//           onActivated: (n) => router.navigate("/")
//       }
//   }
//   Timer { onTriggered: if (hot) alert.show() }  // outside a handler: every viewer
//
// show(options) — a Promise, resolved with { tag } once the browser showed it.
// `options` ({ title, body, tag, icon }) override the element's properties for
// this one notification. Permission is asked only inside a click: browsers
// refuse the question otherwise (Firefox, Safari) or count it as ignored
// (Chrome blocks the site after a few). So a show() before any grant asks
// only when called from a click handler in time, and otherwise fails with
// reason "needs-gesture" without asking. Put the element in a button with
// requestOnClick: true — the question then runs INSIDE the browser's click
// handler (§9.12a rule 8). Once granted, show() needs no click at all.
//
// A hidden page keeps it available: a notification is for a page nobody
// looks at. `activated` fires when the user clicks a notification, with
// { tag }; the browser also brings the tab forward. Chrome on Android shows
// it through a service worker (/_qore/mod/Wui/notification-sw.js).
//
// Broadcast: show() inside an event handler reaches the viewer who sent the
// event; anywhere else (a Timer, a device signal) every viewer — and resolves
// on the first browser that showed it (§9.12a rule 14). `title` is the base
// element's property (it lands on the hidden node as a title attribute).
//
// Needs a secure context (https, or localhost): over plain http the element
// reports permission "unavailable", reason "insecure".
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
