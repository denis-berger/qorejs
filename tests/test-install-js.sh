#!/usr/bin/env bash
# The shipped JS modules (lib/test.js, lib/cli.js, lib/bluez-advertisement.js)
# install under <prefix>/lib/qorejs/js/qorejs/ and an installed qorejs finds
# them by the namespaced bare name — require("qorejs/cli") — at ANY prefix
# (the <exe-dir>/../lib/qorejs/js search dir), from outside the source tree,
# for both require() and importModule(). An installed qoreml finds the QML modules there.
set -u
cd "$(dirname "$0")/.."
BUILD="${QOREJS_BIN:+$(dirname "$QOREJS_BIN")}"
BUILD="${BUILD:-build}"
fails=0
fail() { echo "FAIL: $1"; fails=$((fails+1)); }

PREFIX=$(mktemp -d)
trap 'rm -rf "$PREFIX"' EXIT
if ! cmake --install "$BUILD" --prefix "$PREFIX" >"$PREFIX/install.log" 2>&1; then
    tail -5 "$PREFIX/install.log"
    fail "cmake --install"
    exit 1
fi

# The bluez-*.js files install only with the Qore.DBus plugin
# they require.
HAVE_DBUS=0; [[ -f "$BUILD/qml/Qore/DBus/qmldir" ]] && HAVE_DBUS=1
mods="test qr cli"; [[ $HAVE_DBUS -eq 1 ]] && mods="$mods bluez-common bluez-advertisement bluez-gatt bluez-agent"
for m in $mods; do
    [[ -f "$PREFIX/lib/qorejs/js/qorejs/$m.js" ]] || fail "$m.js not installed"
done

# What cli.js loads from beside itself.
for f in cli-tui.qml cli-view.qml cli-width.qml modal-host.js prompt-line.js; do
    [[ -f "$PREFIX/lib/qorejs/js/qorejs/$f" ]] || fail "$f not installed"
done

# importModule() needs a real ES module; none ships yet, so drop one into the
# installed search dir (the resolution under test is the dir, not the file).
echo 'export var probe = 42;' >"$PREFIX/lib/qorejs/js/qorejs/install-probe.mjs"

# Run from an empty dir with no QOREJS_PATH: only the prefix search dir (or a
# system /usr/lib/qorejs/js, which must not be what satisfied the request).
WORK="$PREFIX/work"
mkdir -p "$WORK"
cat >"$WORK/use.js" <<'EOF'
var t = require("qorejs/test");
var cli = require("qorejs/cli");
t.run("installed modules", function () {
    t.equal(typeof t.ok, "function", "qorejs/test");
    t.equal(typeof cli.resource, "function", "qorejs/cli");
    if (Sys.getenv("HAVE_DBUS") === "1") {
        var adv = require("qorejs/bluez-advertisement");
        t.equal(typeof adv.LEAdvertisement, "function", "qorejs/bluez-advertisement");
        t.equal(typeof require("qorejs/bluez-gatt").GattApplication, "function",
                "qorejs/bluez-gatt");
        t.equal(typeof require("qorejs/bluez-agent").Agent, "function", "qorejs/bluez-agent");
    }
});
var ns = importModule("qorejs/install-probe.mjs");
t.run("importModule finds the prefix dir too", function () {
    t.equal(ns.probe, 42, "importModule resolved the installed .mjs");
});
t.summary();
exit(0);
EOF
out=$(cd "$WORK" && env -u QOREJS_PATH HAVE_DBUS=$HAVE_DBUS "$PREFIX/bin/qorejs" use.js 2>&1)
rc=$?
if [[ $rc -ne 0 ]]; then
    echo "$out"
    fail "installed qorejs could not load the modules (rc $rc)"
fi
case "$out" in *"PASS 2, FAIL 0"*) ;; *) echo "$out"; fail "unexpected output";; esac

# The front-ends of the CLI come up from there, and from a folder with a name that means
# something in a URL.
ODD="$PREFIX/50% #1?"
mkdir -p "$ODD"
cp lib/cli.js lib/cli-*.qml lib/modal-host.js lib/prompt-line.js "$ODD/"
for lib in "qorejs/cli" "$ODD/cli.js"; do
    for run in runTui runView; do
        out=$(cd "$WORK" && env -u QOREJS_PATH QOREJS_TTY=buffer "$PREFIX/bin/qorejs" -e "
            var cli = require('$lib'); cli.$run(cli.tree({ a: {} })); setTimeout(function () { exit(7); }, 50)" 2>&1)
        [[ $? -eq 7 ]] || { echo "$out"; fail "$run of $lib"; }
    done
done

printf 'import QtQml\nimport Tui\nimport Log\nScreen { Timer { running: true; interval: 0; onTriggered: Qt.exit(3) } }\n' >"$WORK/use.qml"
out=$(cd "$WORK" && env -u QML_IMPORT_PATH QOREJS_TTY=buffer "$PREFIX/bin/qoreml" use.qml 2>&1)
[[ $? -eq 3 ]] || { echo "$out"; fail "an installed qoreml does not find Tui and Log"; }

if [[ $fails -eq 0 ]]; then echo "OK"; exit 0; fi
exit 1
