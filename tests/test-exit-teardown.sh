#!/usr/bin/env bash
# The engine is deleted at exit, before the application object: what a script
# left open is closed, and no thread outlives Qt. The engine used to be leaked.
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. What was written to a file that was never closed.
for how in 'exit(0)' ''; do
    rm -f "$tmp/f"
    "$BIN" -e "var f = new QFile('$tmp/f'); f.open(QIODevice.WriteOnly); f.write('hello'); $how"
    [ "$(cat "$tmp/f")" = hello ] || bad "unclosed file lost its data (${how:-auto-quit})"
done

# 2. A temporary directory goes with its owner.
d=$("$BIN" -e 'var d = new QTemporaryDir(); print(d.path()); exit(0)')
[ -n "$d" ] && [ ! -e "$d" ] || bad "temporary directory left behind: '$d'"

# 3. A child the script did not wait for keeps running.
pid=$("$BIN" -e 'var p = new QProcess(); p.start("sleep", ["20"]); p.waitForStarted(2000); print(p.processId()); exit(0)' 2>"$tmp/err")
kill "$pid" 2>/dev/null || bad "child process $pid was killed at exit"
[ -s "$tmp/err" ] && bad "message at exit: $(cat "$tmp/err")"

# 4. Threads still busy at exit: Qt's network thread, and workers just starting.
#    Such crashes hit 3 to 5 % of the runs, so this is a statistical check: 300
#    runs miss one of 2 % once in 400 times.
cat >"$tmp/xhr.js" <<'JS'
var x = new XMLHttpRequest(); x.open("GET", "http://127.0.0.1:9/"); x.send(); exit(0)
JS
echo 'onmessage = function (a) { postMessage(a[0]) }' >"$tmp/w.js"
cat >"$tmp/workers.js" <<'JS'
var a = [];
for (var i = 0; i < 3; i++) { var w = new Worker(__dirname + "/w.js"); w.postMessage(i); a.push(w); }
setTimeout(function () { exit(0) }, Math.random() * 60);
JS
for s in xhr workers; do
    n=$(seq 300 | xargs -P 6 -I{} sh -c '"$0" "$1" >/dev/null 2>&1 || echo $?' "$BIN" "$tmp/$s.js" | sort | uniq -c | tr '\n' ' ')
    [ -z "$n" ] || bad "$s.js: of 300 runs (count, exit code): $n"
done

[ $fail = 0 ] && echo "exit teardown: OK"
exit $fail
