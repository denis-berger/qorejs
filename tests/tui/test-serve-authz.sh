#!/usr/bin/env bash
# requires: httpserver
# Screen-seam per-peer authorization (plans/021-remote-authz.md §6). The screen seam
# has no metaobject to gate, so identity arrives as a `hello` TEXT frame, the
# host resolves it to a principal, and WITHHOLDS the session until then. Five
# assertions:
#   1. a good token → WELCOME + a rendered frame (the session was created);
#   2. a bad token  → ERROR unauthorized, and never WELCOME;
#   3. a control frame BEFORE hello → ERROR "hello required";
#   4. QOREJS_MAX_PENDING caps unidentified peers — the 2nd is refused "busy"
#      (0 = no cap);
#   5. tcp:// under authz is refused at startup (no identity channel);
#   6. a mapped document that does not compile is refused at startup too — every
#      servable doc is probed, not just argv's, and nothing binds a port.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../../build/qorejs}"

srv_log=$(mktemp)
srv_pid=""
port=""
cleanup() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; rm -f "$srv_log"; }
trap cleanup EXIT

# start_host [<QOREJS_MAX_PENDING>]
start_host() {
    : >"$srv_log"
    QOREJS_REMOTE_TOKENS='ops:goodtoken,admin:admtok' \
    QOREJS_MAX_PENDING="${1:-8}" \
        "$BIN" --serve fixtures/serve-authz-app.qml 127.0.0.1:0 >"$srv_log" 2>&1 &
    srv_pid=$!
    port=""
    for _ in $(seq 1 60); do
        port=$(sed -n 's/.*on 127\.0\.0\.1:\([0-9]\+\).*/\1/p' "$srv_log" | head -1)
        [ -n "$port" ] && break
        kill -0 "$srv_pid" 2>/dev/null || { echo "FAIL: server exited early"; cat "$srv_log"; exit 1; }
        sleep 0.05
    done
    [ -n "$port" ] || { echo "FAIL: server never announced a port"; cat "$srv_log"; exit 1; }
}
stop_host() { [ -n "${srv_pid:-}" ] && kill "$srv_pid" 2>/dev/null; srv_pid=""; }

# --- 1: good token is welcomed and a frame renders -----------------------------
start_host
out=$("$BIN" fixtures/serve-authz-client.js "$port" goodtoken 2>&1)
stop_host
printf '%s\n' "$out" | grep -q '^WELCOME ops ops$' || { echo "FAIL: good token not welcomed"; echo "$out"; exit 1; }
printf '%s\n' "$out" | grep -q '^MARK AUTHZ_OK$' || { echo "FAIL: no rendered frame after welcome"; echo "$out"; exit 1; }

# --- 2: bad token is refused, never welcomed -----------------------------------
start_host
out=$("$BIN" fixtures/serve-authz-client.js "$port" nosuchtoken 2>&1)
stop_host
printf '%s\n' "$out" | grep -q '^ERROR unauthorized' || { echo "FAIL: bad token not refused"; echo "$out"; exit 1; }
printf '%s\n' "$out" | grep -q '^WELCOME' && { echo "FAIL: bad token was welcomed"; echo "$out"; exit 1; }

# --- 3: a control frame before hello → hello required --------------------------
start_host
out=$("$BIN" fixtures/serve-authz-client.js "$port" _skip 2>&1)
stop_host
printf '%s\n' "$out" | grep -q 'hello required' || { echo "FAIL: pre-hello frame not gated"; echo "$out"; exit 1; }

# --- 4: pending cap — a 2nd unidentified peer is refused -----------------------
start_host 1
# Hold one pending peer (connects, never sends hello).
"$BIN" fixtures/serve-authz-client.js "$port" _quiet >/tmp/serve-authz-quiet.out 2>&1 &
quiet=$!
sleep 0.4
out=$("$BIN" fixtures/serve-authz-client.js "$port" _quiet 2>&1)
stop_host
kill "$quiet" 2>/dev/null
printf '%s\n' "$out" | grep -q 'too many pending peers' || { echo "FAIL: 2nd pending peer not refused"; echo "$out"; exit 1; }

# ... and 0 is no cap: beside a pending peer, one that identifies gets in.
start_host 0
"$BIN" fixtures/serve-authz-client.js "$port" _quiet >/dev/null 2>&1 &
quiet=$!
sleep 0.4
out=$("$BIN" fixtures/serve-authz-client.js "$port" goodtoken 2>&1)
stop_host
kill "$quiet" 2>/dev/null
printf '%s\n' "$out" | grep -q '^WELCOME ops ops$' || { echo "FAIL: QOREJS_MAX_PENDING=0 refuses peers"; echo "$out"; exit 1; }

# --- 5: tcp:// is refused under authz (no identity channel) --------------------
out=$(QOREJS_REMOTE_TOKENS='ops:goodtoken' "$BIN" --serve fixtures/serve-authz-app.qml tcp://127.0.0.1:0 2>&1)
[ $? -ne 0 ] || { echo "FAIL: tcp:// under authz did not exit nonzero"; echo "$out"; exit 1; }
printf '%s\n' "$out" | grep -q 'no identity channel' || { echo "FAIL: tcp refuse message missing"; echo "$out"; exit 1; }

# --- 6: a mapped doc that does not compile is refused at startup ---------------
# The argv document is fine; only the QOREJS_SERVE_DOCS target is missing. The
# host must fail before binding, or the typo would surface per-connection.
out=$(QOREJS_REMOTE_TOKENS='ops:goodtoken' \
      QOREJS_SERVE_DOCS='ops:fixtures/no-such-doc.qml' \
      timeout 10 "$BIN" --serve fixtures/serve-authz-app.qml 127.0.0.1:0 2>&1)
rc=$?
[ $rc -eq 1 ] || { echo "FAIL: bad mapped doc exited $rc (want 1)"; echo "$out"; exit 1; }
printf '%s\n' "$out" | grep -q 'could not load fixtures/no-such-doc.qml' || {
    echo "FAIL: bad mapped doc not reported"; echo "$out"; exit 1; }
printf '%s\n' "$out" | grep -q 'waiting for clients' && {
    echo "FAIL: host bound a port despite a bad mapped doc"; echo "$out"; exit 1; }

echo "OK"
