#!/usr/bin/env bash
# requires: httpserver
# serveStatic precompressed siblings: <file>.gz goes out as Content-Encoding:
# gzip (type of the plain file, own ETag, Vary) to a client that accepts it;
# the plain file otherwise; a gz-only file is served to gzip clients and is a
# 404 for the rest. curl, not QNetworkAccessManager: QNAM decompresses on its
# own and would hide the encoding.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../build/qorejs}"
command -v curl >/dev/null || { echo "SKIP: curl not installed"; exit 0; }
command -v gzip >/dev/null || { echo "SKIP: gzip not installed"; exit 0; }

tmp=$(mktemp -d); pid=""
cleanup() { [ -n "$pid" ] && kill "$pid" 2>/dev/null; rm -rf "$tmp"; }
trap cleanup EXIT
die() { echo "FAIL: $*"; exit 1; }

mkdir -p "$tmp/root"
printf 'plain-wasm' >"$tmp/root/app.wasm"
printf 'zipped-wasm' | gzip -9 >"$tmp/root/app.wasm.gz"
printf 'only-zipped' | gzip -9 >"$tmp/root/only.js.gz"
printf 'no-sibling' >"$tmp/root/plain.css"

cat >"$tmp/srv.js" <<EOF
var { HttpServer } = require('qore:httpserver');
var s = new HttpServer();
s.serveStatic("$tmp/root", "/");
print("PORT " + s.listen("127.0.0.1", 0));
EOF
"$BIN" "$tmp/srv.js" >"$tmp/srv.log" 2>&1 &
pid=$!
port=""
for _ in $(seq 1 100); do
    port=$(sed -n 's/^PORT //p' "$tmp/srv.log"); [ -n "$port" ] && break; sleep 0.05
done
[ -n "$port" ] || { cat "$tmp/srv.log"; die "server never listened"; }
base="http://127.0.0.1:$port"

hdr() { grep -i "^$1:" "$tmp/h" | head -1 | cut -d: -f2- | tr -d '\r' | sed 's/^ *//'; }
get() {   # <path> [accept-encoding] — body in $tmp/b, headers in $tmp/h, status in $code
    code=$(curl -s -o "$tmp/b" -D "$tmp/h" -w '%{http_code}' ${2:+-H "Accept-Encoding: $2"} "$base$1")
}

get /app.wasm gzip
[ "$code" = 200 ] || die "gzip client: $code"
[ "$(hdr Content-Encoding)" = gzip ] || die "no Content-Encoding: gzip"
[ "$(hdr Content-Type)" = application/wasm ] || die "type $(hdr Content-Type), want the plain file's"
[ "$(gzip -dc "$tmp/b")" = zipped-wasm ] || die "gzip body"
[ "$(hdr Vary)" = Accept-Encoding ] || die "no Vary on the gzip representation"
gztag=$(hdr ETag); [[ "$gztag" == *-gz\" ]] || die "gzip ETag $gztag"
echo "ok: a gzip client gets the .gz sibling (wasm type, Vary, own ETag)"

get /app.wasm "br;q=1.0, gzip;q=0.5"
[ "$(hdr Content-Encoding)" = gzip ] || die "q-valued gzip not accepted"
get /app.wasm "gzip;q=0"
[ -z "$(hdr Content-Encoding)" ] && [ "$(cat "$tmp/b")" = plain-wasm ] || die "gzip;q=0 still got gzip"
get /app.wasm "*"
[ "$(hdr Content-Encoding)" = gzip ] || die "* did not admit gzip"
echo "ok: Accept-Encoding q-values (q=0 refuses, * admits)"

get /app.wasm
[ "$code" = 200 ] && [ "$(cat "$tmp/b")" = plain-wasm ] || die "identity client: $code $(cat "$tmp/b")"
[ -z "$(hdr Content-Encoding)" ] || die "identity client got an encoding"
[ "$(hdr Vary)" = Accept-Encoding ] || die "no Vary on the plain representation"
plaintag=$(hdr ETag); [ "$plaintag" != "$gztag" ] || die "both representations share an ETag"
echo "ok: a client without gzip gets the plain file"

code=$(curl -s -o /dev/null -w '%{http_code}' -H 'Accept-Encoding: gzip' -H "If-None-Match: $gztag" "$base/app.wasm")
[ "$code" = 304 ] || die "gzip revalidate: $code"
code=$(curl -s -o /dev/null -w '%{http_code}' -H "If-None-Match: $gztag" "$base/app.wasm")
[ "$code" = 200 ] || die "the gzip ETag revalidated the plain representation: $code"
echo "ok: each representation revalidates by its own ETag"

get /only.js gzip
[ "$code" = 200 ] && [ "$(gzip -dc "$tmp/b")" = only-zipped ] || die "gz-only to a gzip client: $code"
[[ "$(hdr Content-Type)" == *javascript* ]] || die "gz-only type $(hdr Content-Type)"
get /only.js
[ "$code" = 404 ] || die "gz-only to an identity client: $code, want 404"
echo "ok: gz-only file: served compressed, 404 without gzip"

# A sibling older than its plain file is stale: the plain file goes out.
printf 'replaced-wasm' >"$tmp/root/stale.wasm"
printf 'old-zipped' | gzip -9 >"$tmp/root/stale.wasm.gz"
touch -d '1 hour ago' "$tmp/root/stale.wasm.gz"
get /stale.wasm gzip
[ -z "$(hdr Content-Encoding)" ] && [ "$(cat "$tmp/b")" = replaced-wasm ] || die "stale .gz served"
echo "ok: a .gz older than its plain file is ignored"

get /plain.css gzip
[ "$code" = 200 ] && [ -z "$(hdr Content-Encoding)" ] && [ -z "$(hdr Vary)" ] || die "plain file without a sibling"
echo "ok: no sibling, no encoding, no Vary"
echo "PASS"
