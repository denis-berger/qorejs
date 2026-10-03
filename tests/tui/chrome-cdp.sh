# Sourced by the Wui smoke tests (test-wui-rung0.sh, test-wui-rung1.sh): drive
# a fresh headless Chrome over the DevTools protocol (chrome-cdp.js) in real
# time. --dump-dom with --virtual-time-budget does not wait for WebSocket
# traffic, so a page that renders after a round trip was snapshotted before it
# existed. Expects $chrome, $BIN, $tmp and $port from the caller.
cdp_dom() {   # <path> <WxH> [until-js] [timeout-ms]  ->  $tmp/dom.html
    rm -rf "$tmp/cdp"; mkdir -p "$tmp/cdp"
    "$chrome" --headless=new --disable-gpu --no-sandbox --hide-scrollbars \
        --remote-debugging-port=0 --remote-allow-origins='*' \
        --user-data-dir="$tmp/cdp" about:blank >/dev/null 2>&1 &
    local cpid=$! dport="" wsu="" rc
    for _ in $(seq 1 100); do [ -s "$tmp/cdp/DevToolsActivePort" ] && break; sleep 0.1; done
    dport=$(head -1 "$tmp/cdp/DevToolsActivePort" 2>/dev/null)
    wsu=$(curl -s -X PUT "http://127.0.0.1:$dport/json/new?about:blank" \
          | sed -n 's/.*"webSocketDebuggerUrl": *"\([^"]*\)".*/\1/p')
    timeout 60 "$BIN" chrome-cdp.js "$wsu" "http://127.0.0.1:$port$1" "$2" - "${3:-}" "${4:-15000}" >"$tmp/cdp.out" 2>&1
    rc=$?
    kill "$cpid" 2>/dev/null; wait "$cpid" 2>/dev/null
    sed -n '/^DOM-BEGIN$/,/^DOM-END$/p' "$tmp/cdp.out" | sed '1d;$d' >"$tmp/dom.html"
    [ "$rc" = 0 ] || { grep '^CDP' "$tmp/cdp.out"; return 1; }
}
