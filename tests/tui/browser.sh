# Sourced by the checks in a real browser: opens an empty page in a fresh headless one and sets
# $page to the address at which a check drives it with Chrome's DevTools protocol. Expects $BIN
# and an empty folder $tmp. Chrome or Chromium, or with QOREJS_BROWSER=firefox Firefox, by way of
# firefox-cdp.js, without the extensions of the system. DARK=1: for somebody who likes it dark (Firefox; a check asks Chrome itself).
browser_pids=()
browser_command() {
    if [ "${QOREJS_BROWSER:-}" = firefox ]; then command -v firefox firefox-esr
    else command -v google-chrome chromium chromium-browser; fi 2>/dev/null | head -1
}
open_browser() {    # open_browser [more options for Chrome]
    local browser prof="$tmp/browser" port=""
    browser=$(browser_command); mkdir "$prof"
    if [ "${QOREJS_BROWSER:-}" = firefox ]; then
        cat >"$prof/user.js" <<PREFS
user_pref("focusmanager.testmode", true);
user_pref("layout.css.prefers-color-scheme.content-override", $([ -n "${DARK:-}" ] && echo 0 || echo 1));
user_pref("extensions.enabledScopes", 0);
user_pref("extensions.autoDisableScopes", 15);
user_pref("app.normandy.enabled", false);
user_pref("datareporting.policy.dataSubmissionEnabled", false);
user_pref("toolkit.telemetry.enabled", false);
user_pref("services.settings.server", "data:,");
user_pref("network.captive-portal-service.enabled", false);
user_pref("network.connectivity-service.enabled", false);
PREFS
        "$browser" --headless --no-remote --profile "$prof" --remote-debugging-port=0 about:blank >"$tmp/browser.log" 2>&1 &
        browser_pids+=($!)
        for _ in $(seq 1 200); do
            port=$(sed -n 's/^WebDriver BiDi listening on \(ws:.*\)/\1/p' "$tmp/browser.log"); [ -n "$port" ] && break; sleep 0.1
        done
        "$BIN" firefox-cdp.js "$port" >"$tmp/bridge.log" 2>&1 &
        browser_pids+=($!)
        for _ in $(seq 1 100); do
            page=$(sed -n 's/^page: //p' "$tmp/bridge.log"); [ -n "$page" ] && break; sleep 0.1
        done
    else
        "$browser" --headless=new --disable-gpu --disable-dev-shm-usage --no-sandbox --remote-debugging-port=0 \
            --remote-allow-origins='*' --user-data-dir="$prof" "$@" about:blank >/dev/null 2>&1 &
        browser_pids+=($!)
        for _ in $(seq 1 100); do [ -s "$prof/DevToolsActivePort" ] && break; sleep 0.1; done
        port=$(head -1 "$prof/DevToolsActivePort" 2>/dev/null)
        page=$(curl -s -m 10 -X PUT "http://127.0.0.1:$port/json/new?about:blank" \
               | sed -n 's/.*"webSocketDebuggerUrl": *"\([^"]*\)".*/\1/p')
    fi
    [ -n "$page" ] || { echo "FAIL: $browser does not start"; cat "$tmp"/browser.log "$tmp"/bridge.log 2>/dev/null; return 1; }
}
close_browser() {
    [ ${#browser_pids[@]} -gt 0 ] || return 0
    kill "${browser_pids[@]}" 2>/dev/null; wait "${browser_pids[@]}" 2>/dev/null; browser_pids=()
}
