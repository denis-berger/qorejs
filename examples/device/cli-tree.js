// The CLI model for a REMOTE device — shared by the interactive example
// (cli-app.qml) and its test (tests/tui/fixtures/rung5-cli.qml), because a Tui
// front-end needs a terminal while a test wants plain dispatch() calls. Front-end
// choice is exactly what the cli core keeps out of the model.
//
// The whole point in one line: `cli.qobject(obj)` is a live view of anything
// with Q_PROPERTYs + NOTIFY signals, and a codegen'd `Device` proxy is exactly
// that — so the RouterOS-style shell drives a device across the network with no
// CLI code that knows a socket exists.
//
// build(cli, sys) -> the cli core, already sitting at /system/device.
function build(cli, sys) {
    // cli.qobject reads and writes properties DIRECTLY (obj[k] = v). That is
    // right for a local QObject and wrong for a proxy: assigning a proxy
    // property only changes the CLIENT's copy — the generated setter is what
    // sends the `set` frame (codegen emits a function, not a binding, so a
    // streamed update can't loop back out as a write). Keep the backend's
    // reflection and its live reads; swap the write path.
    var base = cli.qobject(sys);
    var backend = Object.assign({}, base, {      // no object spread (V4, quirk #37)
        update: function (id, patch) {
            Object.keys(patch).forEach(function (k) {
                var setter = "set" + k.charAt(0).toUpperCase() + k.slice(1);
                // A device-side `readonly` property is still a writable PROXY
                // property (the relay assigns it externally), so the reflected
                // schema cannot tell us it is read-only — the missing setter can.
                if (typeof sys[setter] !== "function")
                    throw new Error(k + " is read-only on the device");
                sys[setter](patch[k]);
            });
            // The write is in flight: this still reports the pre-write value,
            // and the next `print` shows the streamed truth.
            return base.get(id);
        }
    });

    var tree = cli.tree({
        system: {
            device: cli.singleton({
                backend: backend,
                // A remote METHOD is not a property write, so it cannot be a
                // `set` — it is a verb. Calls return a Promise while dispatch is
                // synchronous, so the verb reports that it was sent and the
                // result arrives as streamed state (or on the callback below).
                verbs: [
                    cli.verb("toggle", function () {
                        sys.toggleLed().then(function (v) {
                            console.log("toggleLed() -> " + v);
                        }).catch(function (e) {
                            console.log("toggleLed() failed: " + e.message);
                        });
                        return "toggleLed() sent";
                    })
                ]
            })
        }
    });

    tree.dispatch("/system/device");     // start where the device is
    return tree;
}

module.exports = { build: build };
