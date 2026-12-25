#!/usr/bin/env bash
# examples/rtt-cli.js `tap` — the byte-exact claim (plans/023-rtt-cli.md).
#
# tap exists to answer "is this truncated on the wire or in the display?", which
# it can only do if NOTHING is in the path: no VT parser, no UTF-8 reassembly,
# no ANSI stripping, no line buffering. So the assertion is a file compare
# against the exact bytes a separate process sent — including an ANSI run and a
# multi-byte sequence cut across two writes.
#
# Shell, not JS: it needs a second process (the feeder) and a binary file compare.
set -u
cd "$(dirname "$0")"
BIN="${QOREJS_BIN:-../build/qorejs}"

PLUGIN_DIR="$(cd "$(dirname "$BIN")" && pwd)/qml/Qore"
for p in JLink Network; do
    if [[ ! -f "$PLUGIN_DIR/$p/qmldir" ]]; then
        echo "SKIP: binding '$p' not built"
        exit 0
    fi
done

tmp=$(mktemp -d)
trap 'kill "${feed_pid:-}" 2>/dev/null; rm -rf "$tmp"' EXIT

# Start the feeder and read the port it bound off its first line.
mkfifo "$tmp/portpipe"
"$BIN" rtt-fake-feed.js "$tmp/expected.bin" > "$tmp/portpipe" 2>"$tmp/feed.err" &
feed_pid=$!
if ! read -r -t 10 port < "$tmp/portpipe"; then
    echo "FAIL: feeder did not report a port"
    cat "$tmp/feed.err"
    exit 1
fi
if [[ -z "$port" ]]; then
    echo "FAIL: feeder reported an empty port"
    exit 1
fi

# One channel (0) on one openocd-style port, captured to a file for 1 second.
out=$("$BIN" ../examples/rtt-cli.js tap transport=tcp "shell-port=$port" \
        shell-channel=0 log-channel=0 channel=0 "file=$tmp/cap.bin" seconds=1 2>&1)
rc=$?
if [[ $rc -ne 0 ]]; then
    echo "FAIL: tap exited $rc"
    echo "$out"
    exit 1
fi

if [[ ! -s "$tmp/cap.bin" ]]; then
    echo "FAIL: tap captured nothing"
    echo "$out"
    exit 1
fi

if ! cmp -s "$tmp/expected.bin" "$tmp/cap.bin"; then
    echo "FAIL: capture is not byte-identical to what was sent"
    echo "--- expected"; od -An -tx1 "$tmp/expected.bin"
    echo "--- captured"; od -An -tx1 "$tmp/cap.bin"
    exit 1
fi

# The byte count goes to stderr so stdout stays pure capture.
if ! grep -q "tap: $(stat -c%s "$tmp/expected.bin") bytes" <<<"$out"; then
    echo "FAIL: tap did not report the byte count on stderr"
    echo "$out"
    exit 1
fi

# No file= -> the capture goes to stdout, still verbatim.
out2=$("$BIN" ../examples/rtt-cli.js tap transport=tcp "shell-port=$port" \
        shell-channel=0 log-channel=0 channel=0 seconds=1 2>/dev/null)
if [[ "$out2" != *"hello"* ]]; then
    echo "FAIL: stdout capture is empty"
    exit 1
fi

echo "test-rtt-cli-tap: all pass"
