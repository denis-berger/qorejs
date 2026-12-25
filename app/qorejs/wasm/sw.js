// Service worker of the device-served wasm home (build-wasm/web/,
// plans/027-wui-local-home.md §6): lets the page load while the device is down,
// so the IDBFS offline start (§4) works for the device's own page too.
//
// Network first: online, every request goes to the device as before (no
// version drift between page, engine and device); a response is copied into
// the cache. Offline, the cached copy answers. The payload is precached on
// install, so the first visit is already covered — the page's own fetches run
// before this worker controls it.
//
// No second download: every fetch here goes THROUGH the HTTP cache with
// revalidation (`no-cache`; the device's static server sends an ETag), so an
// unchanged file costs a 304, and the page registers this worker only after
// the engine is loaded — its own qorejs.wasm download is then in the HTTP
// cache already. (`cache: "reload"` would re-download ~35 MB per install.)
//
// Browsers install a service worker only from a TRUSTED https origin: a
// self-signed cert the user clicked through refuses it (SecurityError), so on
// such a device nothing here runs and the page behaves as before. A private
// CA or a public cert makes it work with no change.
//
// Never touched: /_qore/ (session probe, login, logout — must reach the
// device or fail), non-GET requests, other origins. The WebSocket bypasses
// service workers anyway.
var CACHE = "qorejs-web";
var PAYLOAD = ["./", "index.html", "wui-wasm.html", "wui.js", "ble-frames.js", "todo.css",
               "qorejs.js", "qorejs.wasm", "qtloader.js"];
// Waiting for the device's response headers past this long, a cached copy
// answers instead (a device on another network can hang rather than refuse).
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
