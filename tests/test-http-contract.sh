#!/usr/bin/env bash
# requires: httpserver
# What a handler returns or throws reaches the client as documented, and static
# files answer what they should (plans/030-global-review.md, R3-7, R3-8, R3-12,
# R3-14 to R3-17).
set -u
cd "$(dirname "$0")"
BIN="$(realpath "${QOREJS_BIN:-../build/qorejs}")"
command -v curl >/dev/null || { echo "SKIP: no curl"; exit 0; }
tmp=$(mktemp -d); trap 'kill $pid 2>/dev/null; rm -rf "$tmp"' EXIT
fail=0
mkdir -p "$tmp/site/sub" "$tmp/other"
echo hello >"$tmp/site/a.txt"; echo index >"$tmp/site/sub/index.html"
echo secret >"$tmp/other/s.txt"; ln -s "$tmp/other/s.txt" "$tmp/site/out.txt"; ln -s "$tmp/site" "$tmp/link"

cat >"$tmp/server.js" <<'JS'
var H = require("qore:httpserver"), web = new H.HttpServer(), dir = argv[1];
web.get("/array", function () { return [1, "b", { c: 3 }] });
web.get("/emptyarray", function () { return [] });
web.get("/object", function () { return { b: 1, a: [new Date(0)] } });
web.get("/objectbody", function () { return { status: 201, body: { a: 1 } } });
web.get("/arraybody", function () { return { type: "application/x-mine", body: [1] } });
web.get("/bytes", function () { return new Uint8Array([104, 105, 33]).subarray(0, 2) });
web.get("/bytesbody", function () { return { body: new Uint8Array([104, 105]) } });
web.get("/length", function () { return { body: "four", headers: { "Content-Length": 9, "X-A": "1" } } });
web.get("/circular", function () { var o = {}; o.o = o; return o });
web.get("/throwtext", function () { throw "text" });
web.get("/rejecttext", function () { return Promise.reject("text") });
web.get("/headers", function (r) { return [r.headers["x-user"], r.headers["cookie"], r.headers["constructor"]] });
web.head("/head", function () { return "12345" });
web.head("/headlength", function () { return { headers: { "Content-Length": 1234 } } });
web.route("ANY", "/any", function (r) { return r.method });
web.stream("GET", "/s/throwfirst", function (q, res) { throw "text" });
web.stream("GET", "/s/throwlate", function (q, res) { res.write("begun"); throw "text" });
web.stream("GET", "/s/reject", function (q, res) { return Promise.reject("text") });
web.stream("GET", "/s/empty", function (q, res) { res.write("a"); res.write(""); res.write(new Uint8Array([98])); res.end("c") });
web.stream("ANY", "/s/any", function (q, res) { res.writeHead(202, { "X-A": "1" }); res.write("a"); res.end() });
web.stream("GET", "/s/after", function (q, res) { res.end("x"); setTimeout(function () { print("after the end: " + res.write("y") + " " + res.end()) }, 20) });
web.serveStatic(dir + "/site", "/files");
web.serveStatic(dir + "/site/", "/slash/");
web.serveStatic(dir + "/link", "/link");
web.serveStatic("/", "/root");
var first = web.listen("127.0.0.1", 0);
web.close();
var again = web.listen("127.0.0.1", 0);
print("PORT " + again + " " + (first > 0 && again > 0 && web.isListening()));
JS
"$BIN" "$tmp/server.js" "$tmp" >"$tmp/out" 2>"$tmp/err" & pid=$!
for _ in $(seq 100); do grep -q PORT "$tmp/out" && break; sleep 0.05; done
port=$(sed -n 's/PORT \([0-9]*\) .*/\1/p' "$tmp/out"); url="http://127.0.0.1:$port"

is() {   # is <name> <expected> <actual>
    if [ "$2" = "$3" ]; then echo "  ok: $1"; else echo "FAIL: $1: '$3', expected '$2'"; fail=1; fi
}
get() { curl -s -m 5 --path-as-is -w '|%{http_code}|%{content_type}' "$@" | tr '\n' '~'; }

is "listen() after close()" "true" "$(sed -n 's/PORT [0-9]* //p' "$tmp/out")"
is "array"               '[1,"b",{"c":3}]|200|application/json'      "$(get $url/array)"
is "a header sent twice" '["a, b","x=1; y=2","c"]|200|application/json' \
    "$(get -H 'X-User: a' -H 'x-user: b' -H 'Cookie: x=1' -H 'cookie: y=2' -H 'Constructor: c' $url/headers)"
is "empty array"         '[]|200|application/json'                   "$(get $url/emptyarray)"
is "object"              '{"b":1,"a":["1970-01-01T00:00:00.000Z"]}|200|application/json' "$(get $url/object)"
is "object as body"      '{"a":1}|201|application/json'              "$(get $url/objectbody)"
is "array as body, own type" '[1]|200|application/x-mine'            "$(get $url/arraybody)"
is "typed array"         'hi|200|application/octet-stream'           "$(get $url/bytes)"
is "typed array as body" 'hi|200|text/plain'                         "$(get $url/bytesbody)"
is "one Content-Length, the real one" 'content-length: 4'            "$(curl -si -m 5 $url/length | tr -d '\r' | grep -i content-length)"
is "no JSON form"        '500'                                       "$(get $url/circular | cut -d'|' -f2)"
is "throw a string"      '500'                                       "$(get $url/throwtext | cut -d'|' -f2)"
is "reject with a string" '500'                                      "$(get $url/rejecttext | cut -d'|' -f2)"
is "stream: throw at once" '500'                                     "$(get $url/s/throwfirst | cut -d'|' -f2)"
is "stream: reject"      '500'                                       "$(get $url/s/reject | cut -d'|' -f2)"
curl -s -m 5 -o "$tmp/late" "$url/s/throwlate"; rc=$?
is "stream: throw late ends incomplete" 'begun 18'                   "$(cat "$tmp/late") $rc"
is "stream: an empty write is no end" 'abc|200|text/plain'           "$(get $url/s/empty)"
get $url/s/after >/dev/null; sleep 0.2
is "stream: write() after end()" 'after the end: false undefined'    "$(grep 'after the end' "$tmp/out")"

# HEAD: the headers of the answer and no body. A body would be taken for the start
# of the next answer, so ask twice on one connection.
printf 'HEAD /head HTTP/1.1\r\nHost: x\r\n\r\nHEAD /any HTTP/1.1\r\nHost: x\r\n\r\nHEAD /files/a.txt HTTP/1.1\r\nHost: x\r\n\r\nHEAD /s/any HTTP/1.1\r\nHost: x\r\n\r\nHEAD /headlength HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n' >"$tmp/heads"
python3 - "$port" "$tmp/heads" >"$tmp/headout" <<'PY'
import socket, sys
s = socket.create_connection(("127.0.0.1", int(sys.argv[1]))); s.sendall(open(sys.argv[2], "rb").read()); s.settimeout(1)
data = b""
try:
    while True:
        b = s.recv(65536)
        if not b: break
        data += b
except OSError: pass
for part in data.decode().split("\r\n\r\n"):
    lines = part.split("\r\n")
    print(lines[0], [l.split(": ")[1] for l in lines if l.lower().startswith("content-length")])
PY
is "HEAD: five answers without a body" "HTTP/1.1 200 OK ['5']~HTTP/1.1 200 OK ['4']~HTTP/1.1 200 OK ['6']~HTTP/1.1 202 Accepted []~HTTP/1.1 200 OK ['1234']~ []~" \
   "$(tr '\n' '~' <"$tmp/headout")"

for m in files slash link; do is "static /$m" 'hello~|200|text/plain' "$(get $url/$m/a.txt)"; done
is "static, root directory /" 'hello~|200|text/plain'                "$(get "$url/root$(realpath "$tmp")/site/a.txt")"
is "static index"        'index~|200|text/html'                      "$(get $url/files/sub)"
is "static: not below the prefix" '404'                              "$(get $url/filesa.txt | cut -d'|' -f2)"
is "static: a link out counts as missing" '404'                      "$(get $url/files/out.txt | cut -d'|' -f2)"
is "static: .. counts as missing" '404'                              "$(get $url/files/../../other/s.txt | cut -d'|' -f2)"
is "static: POST"        '405'                                       "$(get -d x $url/files/a.txt | cut -d'|' -f2)"
is "static: POST to nothing" '404'                                   "$(get -d x $url/files/none | cut -d'|' -f2)"
[ $fail = 0 ] && echo "OK: http contract" || cat "$tmp/err"
exit $fail
