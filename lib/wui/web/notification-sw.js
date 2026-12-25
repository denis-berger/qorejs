// notification-sw.js — the service worker behind Wui's Notification element
// on browsers without `new Notification()` (Chrome on Android): the page calls
// registration.showNotification(), and a click on the notification lands
// here. It controls no page (its scope is /_qore/mod/Wui/); it only relays
// the click to the page that showed it and brings that tab forward. Which one that
// is only the pages know: the right one answers on the message's port.
self.addEventListener("install", function () { self.skipWaiting(); });
self.addEventListener("activate", function (e) { e.waitUntil(self.clients.claim()); });
self.addEventListener("notificationclick", function (e) {
    var d = e.notification.data || {};
    e.notification.close();
    e.waitUntil(self.clients.matchAll({ type: "window", includeUncontrolled: true }).then(function (list) {
        if (!list.length) return self.clients.openWindow ? self.clients.openWindow("/") : undefined;
        return new Promise(function (resolve) {
            list.forEach(function (c) {
                var ch = new MessageChannel();
                ch.port1.onmessage = function () { resolve(c); };
                c.postMessage({ qoreNotification: "click", page: d.page, key: d.key, tag: d.tag }, [ch.port2]);
            });
            // Closed or asleep. A browser lets a click bring a tab forward for a
            // moment only.
            setTimeout(function () { resolve(list[0]); }, 500);
        }).then(function (c) {
            if (typeof c.focus === "function") return c.focus();
        });
    }));
});
