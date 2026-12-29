#!/usr/bin/env bash
# Runs the INSTALLED qorejs (no build tree): packaging/smoke.sh [--lean]
#   --lean  installed with --no-install-recommends: plugins may be unloadable,
#           but must then throw instead of crashing.
set -euo pipefail
unset QML_IMPORT_PATH QOREJS_PATH
export HOME="${HOME:-/tmp}"
# Without a UTF-8 locale, as in a bare container, Qt itself warns on stderr.
[[ $(locale charmap 2>/dev/null) == UTF-8 ]] || export LC_ALL=C.UTF-8
dir=$(mktemp -d); trap 'rm -rf "$dir"' EXIT

# Globals, shipped JS, and nothing printed on stderr (a missing module warns).
out=$(qorejs -e '
    require("qorejs/cli");
    for (var g of ["Sys", "Fs", "Crypto", "Bytes", "Mime", "Log"])
        if (eval("typeof " + g) === "undefined") throw new Error(g + " missing");
    console.log("js ok"); exit(0)' 2>"$dir/err")
echo "$out"
if [[ $out != *"js ok"* || -s $dir/err ]]; then
    echo "FAILED: unexpected output on stderr, or no result:" >&2
    cat "$dir/err" >&2
    exit 1
fi

cat >"$dir/t.qml" <<'QML'
import QtQml
import Tui
import Wui as W
import Log
QtObject {
    property Timer t: Timer { interval: 0; running: true; onTriggered: Qt.exit(0) }
}
QML
qorejs "$dir/t.qml"
qoreml "$dir/t.qml"
echo "qml ok"

qorejs -e '
    var lean = '"$([[ "${1:-}" == --lean ]] && echo true || echo false)"', bad = 0;
    ["network", "sql", "dbus", "serial", "httpserver", "lognet", "jlink", "bluetooth"].forEach(function (n) {
        try { require("qore:" + n); console.log(n, "ok"); }
        catch (e) { console.log(n, lean ? "absent:" : "FAILED:", e.message); if (!lean) bad = 1; }
    });
    exit(bad)'
