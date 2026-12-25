#!/usr/bin/env bash
# The core bindings: nothing a script does to a file or a stream may end the process, and
# a keyed hash never leaves its key out without a word (plans/030-global-review.md, R8-1
# to R8-3).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0
printf 'one\ntwo\n' >"$tmp/lines"

part() {    # part <name> <expected output>; the script comes on stdin
    cat >"$tmp/$1.js"
    ( timeout 20 "$BIN" "$tmp/$1.js" "$tmp" >"$tmp/$1.out" 2>"$tmp/$1.err"; rc=$?
      { [ $rc = 0 ] && [ "$(cat "$tmp/$1.out")" = "$2" ]; } \
          || { echo "FAIL: $1: exit code $rc"; diff <(echo "$2") "$tmp/$1.out"; head -4 "$tmp/$1.err"; } >"$tmp/$1.fail" ) 2>/dev/null &
}

# ---- QTextStream: the device is the script's, not the stream's (R8-1) ----------------
part two-streams 'one' <<'JS'
var f = new QFile(argv[1] + "/lines");
f.open(QIODevice.ReadOnly);
var first = new QTextStream(f);
(function () { new QTextStream(f); })();
gc();
setTimeout(function () { gc(); console.log(first.readLine()); exit(0); }, 20);
JS
part after-the-stream 'header,line' <<'JS'
var f = new QFile(argv[1] + "/log");
f.open(QIODevice.ReadWrite);
(function () { new QTextStream(f).write("header\n"); })();
gc();
setTimeout(function () {
    gc();
    f.write("line\n");
    f.seek(0);
    console.log(f.readAll().toString().trim().split("\n").join());
    exit(0);
}, 20);
JS
part device-first 'true abc
false
nothing left to read ""' <<'JS'
var f = new QFile(argv[1] + "/gone");
f.open(QIODevice.WriteOnly);
var s = new QTextStream(f);
s.write("abc");
f.close();
s.write("too late");
var back = new QFile(argv[1] + "/gone");
back.open(QIODevice.ReadOnly);
console.log(s.isValid(), back.readAll().toString());
f.destroy();
setTimeout(function () {
    s.write("def");
    s.flush();
    console.log(s.isValid());
    console.log("nothing left to read", JSON.stringify(s.readLine()));
    exit(0);
}, 20);
JS
part keeps-the-device 'one' <<'JS'
var s = (function () {
    var f = new QFile(argv[1] + "/lines");
    f.open(QIODevice.ReadOnly);
    return new QTextStream(f);
})();
gc();
setTimeout(function () { gc(); console.log(s.readLine()); exit(0); }, 20);
JS

# ---- numbers Qt does not check (R8-2) ------------------------------------------------
part sizes '8 4 8 4 100000 0' <<'JS'
var f = new QFile(argv[1] + "/lines"), t = new QTemporaryFile(), zero = new QFile("/dev/zero");
f.open(QIODevice.ReadOnly);
t.open();
t.write("one\ntwo\n");
zero.open(QIODevice.ReadOnly);
function again(file) { file.seek(0); return file; }
console.log(f.read(1e12).byteLength, again(f).readLine(1e12).byteLength,
            again(t).read(1e15).byteLength, again(t).readLine(1e12).byteLength,
            zero.read(100000).byteLength, f.read(-1).byteLength);
exit(0);
JS
part encodings 'one one one RangeError RangeError RangeError' <<'JS'
var f = new QFile(argv[1] + "/lines"), out = [];
f.open(QIODevice.ReadOnly);
var s = new QTextStream(f);
[QTextStream.Utf8, QTextStream.Latin1, 8, 9, -1, 100000].forEach(function (e) {
    s.seek(0);
    try { s.setEncoding(e); out.push(s.readLine()); } catch (x) { out.push(x.name); }
});
console.log(out.join(" "));
exit(0);
JS

# ---- QMessageAuthenticationCode, QCryptographicHash: bytes or an error (R8-3) --------
part keys 'same same same same same same
TypeError TypeError TypeError TypeError TypeError TypeError
TypeError TypeError TypeError TypeError TypeError TypeError
TypeError TypeError TypeError TypeError TypeError TypeError
no key: TypeError, an empty one that is meant: b613679a' <<'JS'
var Mac = QMessageAuthenticationCode, Hash = QCryptographicHash, algo = Hash.Sha256;
var around = new Uint8Array([9, 1, 2, 9]);
function row(values, fn) {
    console.log(values.map(function (v) { try { return fn(v); } catch (e) { return e.name; } }).join(" "));
}
row([new Uint8Array([1, 2]), around.subarray(1, 3), new DataView(around.buffer, 1, 2),
     new Uint8Array([1, 2]).buffer, [1, 2], "\x01\x02"], function (v) {
    var mac = new Mac(algo, v);
    mac.addData(v);
    return Mac.hashHex("\x01\x02", v, algo) === Mac.hashHex("\x01\x02", "\x01\x02", algo)
        && mac.resultHex() === Mac.hashHex("\x01\x02", "\x01\x02", algo)
        && Hash.hashHex(v, algo) === Hash.hashHex("\x01\x02", algo) ? "same" : "other";
});
var bad = [null, undefined, 5, {}, [300], true];
row(bad, function (v) { return Mac.hashHex("m", v, algo); });
row(bad, function (v) { var mac = new Mac(algo, v); mac.addData("m"); return mac.resultHex(); });
row(bad, function (v) { return Hash.hashHex(v, algo); });
var mac = new Mac(algo), none = "";
try { mac.resultHex(); } catch (e) { none = e.name; }
mac.setKey("");
console.log("no key:", none + ", an empty one that is meant:", mac.resultHex().slice(0, 8));
exit(0);
JS
wait
for f in "$tmp"/*.fail; do [ -e "$f" ] && { cat "$f"; fail=1; }; done
[ $fail = 0 ] && echo "test-core-crash: OK"
exit $fail
