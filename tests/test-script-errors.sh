#!/usr/bin/env bash
# What a script throws, whatever it is and wherever it is thrown, is reported
# and ends the script with 1. Also: how the loaders find files, resolve paths
# and count lines (plans/030-global-review.md, R2-5, R2-6, R2-11, R2-12, R2-16,
# R2-17, R2-19, R2-20, R2-24).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
QOREML="$(dirname "$BIN")/qoreml"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# expect <name> <exit code> <text the output must have, or ''> <arguments...>
expect() {
    local name="$1" want="$2" text="$3" out rc
    shift 3
    out=$(cd / && timeout 10 "$BIN" "$@" 2>&1); rc=$?
    [ "$rc" = "$want" ] || bad "$name: exit code $rc, want $want — $out"
    if [ -n "$text" ]; then
        grep -qF -- "$text" <<<"$out" || bad "$name: no '$text' in: $out"
    else
        [ -z "$out" ] || bad "$name: unexpected output: $out"
    fi
}
cd "$tmp" || exit 1

# --- 1. main scripts ---
printf '// 1\nfunction f() {\n  throw "a string"\n}\nf()\n' >str.js
expect "throw a string"        1 'Uncaught a string' "$tmp/str.js"
expect "... with its place"    1 'str.js:3'          "$tmp/str.js"
expect "throw null"            1 'Uncaught null'     -e 'throw null'
expect "throw an Error"        1 'Uncaught RangeError: r' -e 'throw new RangeError("r")'
expect "syntax error"          1 'Uncaught SyntaxError'   -e 'a b c'
expect "an Error is a value"   0 ''                  -e 'new Error("only a value")'
: >empty.js
expect "empty script"          0 ''                  "$tmp/empty.js"
printf '#!/usr/bin/env qorejs' >shebang.js
expect "only a shebang"        0 ''                  "$tmp/shebang.js"
expect "no such script"        1 'cannot open'       "$tmp/nosuch.js"

printf 'export var a = 1;\nthrow new Error("in a module")\n' >err.mjs
printf 'throw "a string"\n' >str.mjs
printf 'let b c;\n' >syntax.mjs
printf 'var p = new QCommandLineParser(); p.addHelpOption(); p.process(["x", "--help"]); print("still running")\n' >help.mjs
expect ".mjs throws an Error"  1 'Uncaught Error: in a module' "$tmp/err.mjs"
expect "... with its place"    1 'err.mjs:2'          "$tmp/err.mjs"
expect ".mjs throws a string"  1 'Uncaught a string'  "$tmp/str.mjs"
expect ".mjs syntax error"     1 'Uncaught SyntaxError' "$tmp/syntax.mjs"
expect ".mjs --help"           0 'Usage:'             "$tmp/help.mjs"
timeout 10 "$BIN" "$tmp/help.mjs" | grep -q 'still running' && bad ".mjs --help went on"

# --- 2. modules ---
printf 'exports.half = 1;\nthrow "from the module"\n' >half.js
cat >mods.js <<'JS'
function tried(f) { try { return "returned " + JSON.stringify(f()); } catch (e) { return "threw " + e; } }
print("1", tried(function () { return require("./half") }));
print("2", tried(function () { return require("./half") }));
print("3", tried(function () { return Object.keys(importModule("./err.mjs")) }));
print("4", tried(function () { return Object.keys(importModule("./err.mjs")) }));
print("5", tried(function () { return Object.keys(importModule("./str.mjs")) }));
print("6", tried(function () { return Object.keys(importModule(__filename)) }));
print("7", tried(function () { return require("./lines") }));
print("8", tried(function () { return require("./util").is }));
print("9", tried(function () { return importModule("./esm").is }));
print("10", tried(function () { return require("./sub/user.js") }));
print("11", tried(function () { return require("./onlydir") }));
JS
printf '#!/usr/bin/env qorejs\nvar e = new Error("x");\nmodule.exports = e.lineNumber + " " + e.stack.split("\\n")[0].split(":").pop();\n' >lines.js
mkdir -p util esm onlydir sub
echo 'exports.is = "the file"' >util.js; echo 'export var is = "the file"' >esm.mjs
echo 'export var from = "sub"' >sub/other.mjs; echo 'export var from = "top"' >other.mjs
echo 'module.exports = importModule("./other.mjs").from' >sub/user.js
out=$(cd / && timeout 10 "$BIN" "$tmp/mods.js" 2>&1); rc=$?
[ $rc = 0 ] || bad "modules: exit code $rc"
while IFS='|' read -r line why; do
    grep -qE -- "^$line" <<<"$out" || bad "$why: want '$line' in: $out"
done <<'EOF'
1 threw from the module$|require() of a module that throws a string
2 threw from the module$|... again
3 threw Error: in a module$|importModule() of a module that throws
4 threw Error: in a module$|... again
5 threw a string$|importModule() of a module that throws a string
6 threw TypeError: .*already runs as a script|importModule() of the main script
7 returned "2 2"$|line numbers in a required module
8 returned "the file"$|require(): a directory hides the file
9 returned "the file"$|importModule(): a directory hides the file
10 returned "sub"$|importModule() in a required module
11 threw URIError: require: cannot resolve|require() of a directory
EOF

# --- 3. callbacks ---
cat >cb.js <<'JS'
setTimeout(function () { throw "from a timer" }, 1);
var t = [];
[undefined, "text", 5].forEach(function (f) {
    [[f, 10], [f, 10, "arg"]].forEach(function (a) {
        try { setTimeout.apply(null, a); t.push("taken") } catch (e) { t.push(e.name) }
    });
});
print(t.join());
["9e9", Infinity, 4294967297].forEach(function (ms) {
    var h = setTimeout(function () { print("fired at once:", ms) }, ms);
    setTimeout(function () { clearTimeout(h) }, 60);
});
setTimeout(function (a, b) { print("args", a, b) }, -5, 1, 2);
onSignal("SIGUSR1", function () { setTimeout(exit, 100, 0); throw "from a signal" });
setTimeout(function () { var k = new QProcess(); k.start("kill", ["-USR1", new QFileInfo("/proc/self").canonicalFilePath().split("/").pop()]); k.waitForFinished(2000) }, 80);
JS
out=$(timeout 10 "$BIN" cb.js 2>&1); rc=$?
[ $rc = 0 ] || bad "callbacks: exit code $rc — $out"
grep -q 'in timer callback: from a timer' <<<"$out" || bad "a string thrown in a timer: $out"
grep -q 'in signal handler: from a signal' <<<"$out" || bad "a string thrown in onSignal: $out"
grep -qx 'TypeError,TypeError,TypeError,TypeError,TypeError,TypeError' <<<"$out" || bad "timer callbacks that are no functions: $out"
grep -q 'fired at once' <<<"$out" && bad "a delay beyond 2^31 ms: $out"
grep -qx 'args 1 2' <<<"$out" || bad "timer arguments: $out"

# --- 4. signalToPromise() of a signal that is not there ---
# Alone it must not keep the process; it must not end it either.
expect "signalToPromise typo"  0 'rejected TypeError' -e '
    signalToPromise(new QTimer(), "nosuch").then(null, function (e) { print("rejected", e.name) })'
expect "... with work pending" 0 'the timer ran' -e '
    signalToPromise(new QTimer(), "nosuch").then(null, function () {});
    setTimeout(function () { print("the timer ran") }, 100)'

# --- 5. QML_IMPORT_PATH: the first entry wins, as in Qt ---
for d in one two; do
    mkdir -p "$d/Twin"; echo 'module Twin
T 1.0 T.qml' >"$d/Twin/qmldir"
    printf 'import QtQml\nQtObject { property string from: "%s" }\n' $d >"$d/Twin/T.qml"
done
printf 'import QtQml\nimport Twin\nT { property Timer t: Timer { running: true; interval: 1; onTriggered: { console.log("from " + from); Qt.exit(0) } } }\n' >twin.qml
for host in "$BIN" "$QOREML"; do
    out=$(QML_IMPORT_PATH="$tmp/one:$tmp/two" timeout 10 "$host" twin.qml 2>&1)
    [ "$out" = "from one" ] || bad "$(basename "$host"): QML_IMPORT_PATH order: $out"
done

[ $fail = 0 ] && echo "ok: thrown values, module lookup, import path"
exit $fail
