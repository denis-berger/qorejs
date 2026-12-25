#!/usr/bin/env bash
# onSignal() when the process has no file descriptor left: it throws and leaves
# the signal alone (it used to ignore SIGTERM from then on), and its pipe is not
# handed to child processes (plans/030-global-review.md, R2-14).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0
bad() { echo "FAIL: $*"; fail=1; }

cat >"$tmp/full.js" <<'JS'
var held = [];
for (;;) { var f = new QFile("/dev/null"); if (!f.open(QIODevice.ReadOnly)) break; held.push(f); }
try { onSignal("SIGTERM", function () {}); print("registered"); } catch (e) { print("threw", e.message); }
held.forEach(function (f) { f.close(); });
print("ready");
setTimeout(function () { exit(7) }, 5000);
JS
(ulimit -n 64; exec stdbuf -oL "$BIN" "$tmp/full.js") >"$tmp/out" 2>&1 & pid=$!
for _ in $(seq 100); do grep -q ready "$tmp/out" && break; sleep 0.05; done
grep -q 'threw onSignal: cannot create a pipe' "$tmp/out" || bad "no error: $(cat "$tmp/out")"
kill -TERM $pid; wait $pid 2>/dev/null; rc=$?
[ $rc = 143 ] || bad "SIGTERM did not end the process: exit code $rc"

fds() { "$BIN" -e "$1"' var p = new QProcess(); p.start("sh", ["-c", "ls /proc/self/fd | wc -l"]); p.waitForFinished(3000); print(p.readAllStandardOutput().toString().trim()); exit(0)'; }
without=$(fds ''); with=$(fds 'onSignal("SIGUSR1", function () {});')
[ -n "$without" ] && [ "$without" = "$with" ] || bad "a child inherits the pipe: $with descriptors, $without without onSignal"

[ $fail = 0 ] && echo "ok: onSignal without descriptors"
exit $fail
