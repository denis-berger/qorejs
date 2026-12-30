// The command tree for a remote device: cli-app.qml runs it in a terminal, the tests without one.
// `cli.qobject` works with any object that has properties and signals, so with a `Device` proxy too.
//
// build(cli, sys) -> the core, at /system/device.
function build(cli, sys) {
    // cli.qobject writes obj[k] = v. On a proxy that changes only the copy here; its setter sends
    // it to the device. The rest of the backend is as it is.
    var base = cli.qobject(sys);
    var backend = Object.assign({}, base, {      // no object spread (V4, quirk #37)
        update: function (id, patch) {
            Object.keys(patch).forEach(function (k) {
                var setter = "set" + k.charAt(0).toUpperCase() + k.slice(1);
                // Read-only on the device: the proxy has the property, but no setter.
                if (typeof sys[setter] !== "function")
                    throw new Error(k + " is read-only on the device");
                sys[setter](patch[k]);
            });
            // Still the old value: the new one comes from the device.
            return base.get(id);
        }
    });

    var tree = cli.tree({
        system: {
            device: cli.singleton({
                backend: backend,
                // A method is a verb. It returns before the device has answered.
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
