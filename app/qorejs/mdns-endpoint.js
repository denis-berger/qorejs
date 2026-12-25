// `mdns:<name>` client endpoints — embedded as qrc:/qorejs/mdns-endpoint.js.
// runRemoteUi / runRemoteState run THIS instead of their host when the address
// token is `mdns:<name>` (plans/027-wui-local-home.md §6): resolve it through
// Avahi, rewrite argv[1] to the `<scheme>://<address>:<port>` form both
// clients already parse, then start the real client. Resolving is async (a
// name Avahi cannot find costs a 5 s timeout, so the candidates are asked in
// parallel), hence this indirection instead of a pre-step.
//
// The host kind to look for is set by the C++ caller as __qoreMdnsMode:
// "screen" (--remote-ui wants a --serve host) or "state" (--remote-state).
var shared = require(':/qorejs/remote-shared.js');

var remoteUi = __qoreMdnsMode === "screen";
var name = String(argv[1]).slice("mdns:".length);
var mdnsClient = null;      // the --remote-ui document, held for process life

if (!name) {
    console.error("qorejs: mdns: needs a name (mdns:<name>) — list hosts with qorejs --discover");
    exit(1);
} else {
    shared.resolveMdns(name, remoteUi ? "screen" : "state", function (err, h) {
        if (err) { console.error("qorejs: " + err); exit(1); return; }
        print("mDNS: \"" + h.name + "\" is " + h.url + " (" + h.host + ")");
        argv[1] = h.url;
        if (!remoteUi) {
            require(':/qorejs/remote-state-host.js');
            return;
        }
        var comp = Qt.createComponent("qrc:/qorejs/remote-client.qml");
        mdnsClient = comp.status === 1 /* Ready */ ? comp.createObject(null) : null;
        if (!mdnsClient) {
            console.error("qorejs: remote-ui load error: " + comp.errorString());
            exit(1);
        }
    });
}
