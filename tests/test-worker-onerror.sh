#!/usr/bin/env bash
# What a worker does not catch goes to `onerror` of its host, also when that is set after the
# worker has failed, or else to stderr. And the globals a worker shares with a main script
# (plans/030-global-review.md, R15-5, R15-6).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
echo 'nope();' >"$tmp/top.js"
echo 'throw "just text";' >"$tmp/text.js"
echo 'onmessage = function (a) { null.x }; ' >"$tmp/message.js"
cat >"$tmp/globals.js" <<'JS'
function kind(f) { try { f(); return "fine"; } catch (e) { return e.name; } }
Log.get("work").inf("line of a worker");
postMessage([typeof Sys.pid, typeof Fs, typeof Crypto, typeof Bytes, typeof Mime, Log === Log,
             kind(function () { Log.callbackBackend(function () {}) }),
             kind(function () { Log.addBackend(Log.fileBackend("/dev/null")) })].join(" "));
JS
cat >"$tmp/host.js" <<'JS'
var dir = __dirname + "/", said = {}, n = 0;
function up(name, poke) {
    var w = new Worker(dir + name + ".js");
    var end = Date.now() + 40; while (Date.now() < end) ;     // it has failed by now
    w.onerror = function (a) { said[name] = a[0].message + " @" + /[a-z]+\.js:\d+/.test(a[0].stack); w.terminate(); if (++n === 4) done(); };
    if (poke) w.postMessage(1);
}
up("top"); up("text"); up("message", true); up("missing");
function done() {
    ["top", "text", "message", "missing"].forEach(function (k) { print(k + ": " + said[k].replace(dir, "")); });
    Log.get("work").inf("line of the host");
    var w = new Worker(dir + "globals.js");
    w.onmessage = function (a) {
        print(a[0]);
        print("history: " + Log.history().filter(function (r) { return r.category === "work"; }).map(function (r) { return r.msg; }).join(", "));
        exit(0);
    };
}
setTimeout(function () { print("timeout " + JSON.stringify(said)); exit(1); }, 5000);
JS
cat >"$tmp/plain.js" <<'JS'
var w = new Worker(__dirname + "/top.js");
if (argv[1] === "now") { var end = Date.now() + 60; while (Date.now() < end) ; exit(0); }
JS
want="top: ReferenceError: nope is not defined @true
text: just text @true
message: TypeError: Cannot read property 'x' of null @true
missing: cannot open missing.js: No such file or directory @false
number object object object object true TypeError TypeError
history: line of the host, line of a worker"
got=$("$BIN" "$tmp/host.js" 2>"$tmp/err" | grep -v "^line of"); fail=0
[ "$got" = "$want" ] || { echo "FAIL: got"; echo "$got"; fail=1; }
grep -q uncaught "$tmp/err" && { echo "FAIL: on stderr as well"; cat "$tmp/err"; fail=1; }
for how in later now; do          # also when the host leaves before its event loop runs
    "$BIN" "$tmp/plain.js" $how 2>&1 | grep -c "top.js: uncaught ReferenceError" | grep -qx 1 || { echo "FAIL: without a handler, $how"; fail=1; }
done
[ $fail = 0 ] && echo "worker onerror: OK"
exit $fail
