#!/usr/bin/env bash
# Tests QOREJS_PATH resolution: bare module names (no ./ prefix) are looked
# up in each colon-separated directory listed in QOREJS_PATH.
set -u
BIN="${QOREJS_BIN:-../build/qorejs}"
fails=0
check() { if [[ "$1" != "$2" ]]; then echo "FAIL: $3: got '$1', want '$2'"; fails=$((fails+1)); fi; }

tmpdir=$(mktemp -d)
tmpdir2=$(mktemp -d)
tmpscript=$(mktemp --suffix=.js)
tmpscript2=$(mktemp --suffix=.js)
# Single trap — bash only keeps the most-recent `trap … EXIT`, so each
# previous one was clobbered. Accumulate all cleanups into one.
trap 'rm -rf "$tmpdir" "$tmpdir2"; rm -f "$tmpscript" "$tmpscript2"' EXIT

# A simple module installed into the search-path directory.
cat >"$tmpdir/pathmod.js" <<'JS'
module.exports = "from-qorejs-path";
JS

cat >"$tmpscript" <<'JS'
const m = require("pathmod");
if (m !== "from-qorejs-path") { console.error("FAIL: got", m); exit(1); }
console.log("OK: require_path");
exit(0);
JS

out=$(QOREJS_PATH="$tmpdir" "$BIN" "$tmpscript" 2>&1)
rc=$?
check "$rc" "0" "QOREJS_PATH exit code"
check "$out" "OK: require_path" "QOREJS_PATH output"

# Multiple colon-separated dirs: module found in second dir.
cat >"$tmpdir2/secondmod.js" <<'JS'
module.exports = "second-dir";
JS

cat >"$tmpscript2" <<'JS'
const m = require("secondmod");
if (m !== "second-dir") { console.error("FAIL: got", m); exit(1); }
console.log("OK: require_path2");
exit(0);
JS

out=$(QOREJS_PATH="$tmpdir:$tmpdir2" "$BIN" "$tmpscript2" 2>&1)
rc=$?
check "$rc" "0" "QOREJS_PATH multi-dir exit code"
check "$out" "OK: require_path2" "QOREJS_PATH multi-dir output"

if (( fails > 0 )); then
    echo "$fails require_path check(s) failed."
    exit 1
fi
echo "OK: require_path"
