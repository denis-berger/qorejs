// Service worker of the wasm page a device serves (plans/027-wui-local-home.md §6): the page loads
// while the device is down.
//
// Network first, so that page, engine and device are of one version; the cache answers when nobody
// else does. Everything goes through the HTTP cache with revalidation (`no-cache`), so an unchanged
// file costs a 304 and not a download of qorejs.wasm.
//
// Browsers install it from a trusted https origin only, not behind a certificate warning.
//
// Never touched: /_qore/ (a login must reach the device or fail), other methods, other origins.
var CACHE = "qorejs-web";
var PAYLOAD = ["./", "index.html", "wui-wasm.html", "wui.js", "ble-frames.js",
               "qorejs.js", "qorejs.wasm", "qtloader.js"];
// A device on another network may hang instead of refusing: after this long the cache answers.
var HEADERS_TIMEOUT_MS = 5000;

self.addEventListener("install", function (e) {
    e.waitUntil(caches.open(CACHE).then(function (c) {
        return c.addAll(PAYLOAD.map(function (p) { return new Request(p, { cache: "no-cache" }); }));
    }).then(function () { return self.skipWaiting(); }));
});

self.addEventListener("activate", function (e) {
    e.waitUntil(self.clients.claim());
});

function cached(req) {
    // The page is opened with a query (?app=remote&ws=...): match the file.
    return caches.match(req, { ignoreSearch: true });
}

self.addEventListener("fetch", function (e) {
    var req = e.request, url = new URL(req.url);
    if (req.method !== "GET" || url.origin !== self.location.origin ||
        url.pathname.indexOf("/_qore/") === 0)
        return;
    e.respondWith(new Promise(function (resolve, reject) {
        var settled = false;
        function answer(r) { if (!settled) { settled = true; resolve(r); } }
        var net = fetch(req).then(function (res) {
            if (res.ok) {
                var copy = res.clone();
                caches.open(CACHE).then(function (c) {
                    return c.put(new Request(url.origin + url.pathname), copy);
                });
            }
            answer(res);
            return res;
        });
        var timer = setTimeout(function () {
            cached(req).then(function (r) { if (r) answer(r); });
        }, HEADERS_TIMEOUT_MS);
        net.catch(function (err) {
            cached(req).then(function (r) {
                clearTimeout(timer);
                if (r) answer(r);
                else if (!settled) { settled = true; reject(err); }
            });
        }).then(function () { clearTimeout(timer); });
    }));
});
