// notification-sw.js — the service worker behind Wui's Notification element
// on browsers without `new Notification()` (Chrome on Android): the page calls
// registration.showNotification(), and a click on the notification lands
// here. It controls no page (its scope is /_qore/mod/Wui/); it only relays
// the click to the page that showed it and brings that tab forward.
self.addEventListener("install", function () { self.skipWaiting(); });
self.addEventListener("activate", function (e) { e.waitUntil(self.clients.claim()); });
self.addEventListener("notificationclick", function (e) {
    var d = e.notification.data || {};
    e.notification.close();
    e.waitUntil(self.clients.matchAll({ type: "window", includeUncontrolled: true }).then(function (list) {
        list.forEach(function (c) {
            c.postMessage({ qoreNotification: "click", page: d.page, key: d.key, tag: d.tag });
        });
        var target = list[0];
        if (target && typeof target.focus === "function") return target.focus();
        if (self.clients.openWindow) return self.clients.openWindow("/");
    }));
});
