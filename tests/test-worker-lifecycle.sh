#!/usr/bin/env bash
# How a Worker ends, and what the process does about it. Each case is a process
# of its own: the point is mostly whether it exits, and with what.
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0

w() { printf '%s\n' "$2" >"$tmp/$1"; }
w none.js     '1'
w handler.js  'onmessage = function (a) { postMessage(a[0]) }'
w spin.js     'postMessage("up"); while (true) {}'
w outer.js    'var i = new Worker(__dirname + "/spin.js"); i.onmessage = function () { postMessage("up") }; onmessage = function () {}'
w throws.js   'throw new Error("top level")'
w string.js   'throw "a string"'
w module.mjs  'throw new Error("in a module")'
w hthrows.js  'onmessage = function () { throw new Error("in the handler") }'
w undef.js    'postMessage(undefined)'
w stuck.js    'postMessage("up"); var p = new QProcess(); p.start("sleep", ["4"]); p.waitForFinished(-1)'

# expect <name> <exit code> <pattern in the output, or ""> <host script>
expect() {
    local out rc
    out=$(cd "$tmp" && timeout 10 "$BIN" -e "$4" 2>&1); rc=$?
    if [ "$rc" != "$2" ] || ! grep -q -- "$3" <<<"$out"; then
        echo "FAIL: $1: exit code $rc, expected $2 and output matching '$3':"; echo "$out" | sed 's/^/    /'
        return 1
    fi
    echo "ok: $1"
}

run() { n=$((n + 1)); expect "$@" >"$tmp/out.$n" & pids+=($!); }
n=0; pids=()
run "a worker with nothing to do lets the process end"  0 ""  'new Worker("none.js")'
run "terminate() before the worker has started"         0 ""  'new Worker("handler.js").terminate()'
run "terminate() of an idle worker"                     0 ""  'var w = new Worker("handler.js"); w.onmessage = function () { w.terminate() }; w.postMessage(1)'
run "terminate() stops an endless loop"                 0 ""  'var w = new Worker("spin.js"); w.onmessage = function () { w.terminate() }'
run "terminate() stops the workers a worker started"    0 ""  'var w = new Worker("outer.js"); w.onmessage = function () { w.terminate() }'
run "exit() with a worker in an endless loop"           3 ""  'new Worker("spin.js").onmessage = function () { exit(3) }'
run "exit() with a worker stuck in a native call"       4 "abandoned" 'new Worker("stuck.js").onmessage = function () { setTimeout(function () { exit(4) }, 300) }'
run "a destroyed session takes its worker along"        0 ""  'var s = new Session(); s.evaluate("new Worker(\"spin.js\")"); setTimeout(function () { s.destroy() }, 200)'
run "a missing script is reported"                      0 "cannot open .*nosuch.js" 'new Worker("nosuch.js")'
run "an error at top level is reported"                 0 "throws.js: uncaught Error: top level" 'new Worker("throws.js")'
run "a thrown string is reported"                       0 "string.js: uncaught a string" 'new Worker("string.js")'
run "an error in a module is reported"                  0 "module.mjs: uncaught Error: in a module" 'new Worker("module.mjs")'
run "an error in the worker's handler is reported"      0 "uncaught Error: in the handler" 'var w = new Worker("hthrows.js"); w.postMessage(1); setTimeout(function () { w.terminate() }, 300)'
run "an error in the host's handler is reported"        0 "onmessage handler: Error: in the host" 'var w = new Worker("handler.js"); w.onmessage = function () { w.terminate(); throw new Error("in the host") }; w.postMessage(1)'
run "postMessage(undefined) throws in the worker too"   0 "not JSON-serializable" 'new Worker("undef.js")'
run "a worker leaves the host's own timers alone"       0 "late" 'var w = new Worker("handler.js"); w.onmessage = function () { w.terminate(); var t = new QTimer(); t.singleShot = true; t.timeout.connect(function () { print("late") }); t.start(100) }; w.postMessage(1)'
for p in "${pids[@]}"; do wait "$p" || fail=1; done
cat "$tmp"/out.*
exit $fail
