#!/usr/bin/env bash
# The demo page of plans/034-wui-github-pages.md as the static files it is published as,
# below a folder like on GitHub Pages: wasm-site-check.js uses it like a visitor.
#
# Opt-in like the other browser smokes: QOREJS_WEB_SMOKE=1, plus a wasm build
# (QOREJS_WASM_DIR, default ../../build-wasm), a browser (browser.sh), python3 and curl.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"
. ./browser.sh
SITE="${QOREJS_WASM_DIR:-../../build-wasm}/pages"
[ "${QOREJS_WEB_SMOKE:-}" = 1 ] || { echo "SKIP: set QOREJS_WEB_SMOKE=1 to run"; exit 0; }
[ -f "$SITE/index.html" ] || { echo "SKIP: no demo page in $SITE"; exit 0; }
[ -n "$(browser_command)" ] || { echo "SKIP: no browser found"; exit 0; }
command -v python3 >/dev/null || { echo "SKIP: python3 not installed"; exit 0; }
command -v curl >/dev/null || { echo "SKIP: curl not installed"; exit 0; }

tmp=$(mktemp -d); web_pid=""
cleanup() {
    close_browser
    [ -n "$web_pid" ] && kill "$web_pid" 2>/dev/null
    # The browser's other processes may still be writing their last files.
    for _ in 1 2 3 4 5; do rm -rf "$tmp" 2>/dev/null && break; sleep 0.3; done
}
trap cleanup EXIT

mkdir "$tmp/root"; ln -s "$(realpath "$SITE")" "$tmp/root/qorejs"
python3 -I -u -m http.server 0 --bind 127.0.0.1 --directory "$tmp/root" >"$tmp/web.log" 2>&1 &
web_pid=$!
port=""
for _ in $(seq 1 100); do
    port=$(sed -n 's/^Serving HTTP on .* port \([0-9]*\) .*/\1/p' "$tmp/web.log"); [ -n "$port" ] && break; sleep 0.1
done
[ -n "$port" ] || { echo "FAIL: no web server"; cat "$tmp/web.log"; exit 1; }
site="http://127.0.0.1:$port/qorejs/"

fails=0
# The license page: filled in, and what it names is there.
curl -s "${site}licenses.html" >"$tmp/licenses.html"
if grep -q '@' "$tmp/licenses.html" || ! grep -qE 'tree/[0-9a-f]{40}"' "$tmp/licenses.html"; then
    echo "FAIL: licenses.html is not filled in"; fails=1
else
    echo "ok: licenses.html names the commit"
fi
for file in $(grep -oE '(href)="[^"]*"' "$tmp/licenses.html" | cut -d'"' -f2 | grep -v '^https:\|^data:'); do
    code=$(curl -s -o /dev/null -w '%{http_code}' "$site$file")
    [ "$code" = 200 ] || { echo "FAIL: licenses.html links to $file ($code)"; fails=1; }
done

open_browser || exit 1
"$BIN" wasm-site-check.js "$page" "$site" || fails=1
# Everything the page itself loads has its version (alarm.wav is the example's).
if grep '"GET ' "$tmp/web.log" | grep -vE '\?v=[0-9a-f]{12} |/qorejs/(\?[a-z0-9]+)? |licenses|gpl-3|alarm\.wav'; then
    echo "FAIL: files without the version of the page"; fails=1
fi
grep -E '" (4|5)[0-9][0-9] ' "$tmp/web.log" && { echo "FAIL: the page asks for files that are not there"; fails=1; }

[ "$fails" = 0 ] && echo "ALL PASS"
exit "$fails"
