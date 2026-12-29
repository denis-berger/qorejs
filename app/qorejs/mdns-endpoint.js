// Runs in place of a client whose address is `mdns:<name>`: asks Avahi, puts the real address into
// argv[1] and starts the client. __qoreMdnsMode, from remote-mode.cpp, is the kind of host to look
// for: "screen" for --remote-ui, "state" for --remote-state.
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
        var refused = shared.announcedLinkError(h);
        if (refused) { console.error("qorejs: " + refused); exit(1); return; }
        print("mDNS: \"" + h.name + "\" is " + h.url + " (" + h.host + ")");
        // No TLS knob: plain ws is the normal case on a LAN, but a name anybody
        // there can announce is about to get a credential.
        if (h.scheme === "ws" &&
            (Sys.getenv("QOREJS_REMOTE_TOKEN") || Sys.getenv("QOREJS_REMOTE_PRINCIPAL_TOKEN")))
            console.warn("qorejs: ⚠ sending the token unencrypted to a host found over mDNS" +
                         " (set QOREJS_TLS_CA to require wss)");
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
