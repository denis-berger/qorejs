#!/usr/bin/env bash
# How long a bonded phone takes to connect again to `--serve-state --ble`: a timeline for each LE
# connection and a table of the gaps (plans/027-wui-local-home.md §8.3 has the results).
#
#   sudo scripts/ble-reconnect-timing.sh                 # capture, Ctrl-C = digest
#   sudo scripts/ble-reconnect-timing.sh cap trace.txt   # capture into given file
#   scripts/ble-reconnect-timing.sh dig trace.txt        # re-digest a capture
#
#   1. host up:   QOREJS_REMOTE_TOKENS=... qorejs --serve-state \
#                     examples/device/device.qml --ble
#   2. start this script, then in Chrome on the phone tap the page link
#   3. drop the link as often as wanted: `bluetoothctl disconnect <phone>`, or Bluetooth off
#      and on at the phone. The page connects again without a tap.
#   4. Ctrl-C. The raw snoop stays beside the trace.
#
# The times are from the controller's connect event on, without the phone's scan before it:
#   peer          the address on air (an RPA changes per connect) and, where
#                 BlueZ resolved it, the identity behind it
#   encrypted     Encryption Change: a bonded pair encrypts without pairing
#   first ATT     the phone's first request, and which (the device's own probing
#                 of the phone is not counted)
#   discovery     the phone's GATT db requests: few or none if it has them in its cache
#   subscribe     the CCCD write (startNotifications)
#   handshake     the device's answer to the page's read of RX ({"v":1,"mtu"})
#   first write   the page's first data frame (the hello)
#   dump          notifications until the first 0.5 s gap: the interface and the state
#   disconnect    after how long, and by which side (the HCI reason)
set -euo pipefail

HCI="${QOREJS_BLE_HCI:-hci0}"

digest() {  # digest <trace.txt>
    awk '
    function ts(x,    a, b, s) {              # "21:04:24.783790" -> seconds
        split(x, a, "."); split(a[1], b, ":")
        s = b[1] * 3600 + b[2] * 60 + b[3]
        if (a[2] != "") s += ("0." a[2])
        return s
    }
    function ms(t) { return t < 0 ? "?" : sprintf("%.0f", (t - t0) * 1000) }
    function field(l, re,    v) {             # the text after the pattern `re`
        if (l !~ re) return ""
        v = l; sub(".*" re, "", v); sub(/[ \t]+$/, "", v)
        return v
    }
    function strip(v) { sub(/ \(0x[0-9a-f]+\)/, "", v); return v }
    function open_seg() {
        if (open) emit()                      # missed the disconnect
        open = 1; n++
        t0 = t; wall = htime
        rpa = rpa_type = identity = iv = phy = ""
        t_enc = t_att = t_sub = t_hs = t_wr = t_ntf = last_ntf = t_dc = -1; att_op = ""
        dcr = ""
        n_grp = n_typ = n_find = n_blob = n_ntf = ntf_bytes = 0; ntf_done = 0
        up[n] = t0
    }
    function att(l, dir,    op, len) {
        op = field(l, "ATT: "); op = strip(op)
        len = op; sub(/.* len /, "", len); sub(/[^0-9].*$/, "", len)
        if (dir == "rx") {                    # from the phone
            if (t_att < 0) { t_att = t; att_op = op; sub(/ len [0-9]+$/, "", att_op) }
            if (op ~ /^Read By Group Type Request/) n_grp++
            else if (op ~ /^Read By Type Request/) n_typ++
            else if (op ~ /^Find Information Request/) n_find++
            else if (op ~ /^Read Blob Request/) n_blob++
            else if (op ~ /^Write Request/ && t_sub < 0) t_sub = t
            else if (op ~ /^Write Command/ && t_wr < 0) t_wr = t
        } else {                              # from the device
            if (op ~ /^Read Response/ && t_hs < 0) t_hs = t
            if (op ~ /^Handle Value Notification/ && !ntf_done) {
                n_ntf++; ntf_bytes += (len == "" ? 0 : len)
                if (t_ntf < 0) t_ntf = t
                last_ntf = t
            }
        }
    }
    function emit() {
        printf "== connect #%d  %s\n", n, wall
        printf "   peer:          %s%s%s\n", rpa_type, (rpa_type == "" ? "" : " "), rpa
        if (identity != "") printf "   identity:      %s\n", identity
        printf "   interval:      %s\n", (iv == "" ? "?" : iv)
        if (phy != "") printf "   PHY:           %s\n", phy
        printf "   encrypted:     %s ms\n", ms(t_enc)
        if (t_att >= 0) {
            printf "   first ATT:     %s ms (%s)\n", ms(t_att), att_op
            printf "   discovery:     %d group / %d type / %d find-info / %d blob requests from the phone\n", \
                n_grp, n_typ, n_find, n_blob
        }
        if (t_sub >= 0) printf "   subscribe:     %s ms\n", ms(t_sub)
        if (t_hs >= 0)  printf "   handshake:     %s ms\n", ms(t_hs)
        if (t_wr >= 0)  printf "   first write:   %s ms\n", ms(t_wr)
        if (t_ntf >= 0) printf "   dump:          %s .. %s ms — %d notifications, %d bytes\n", \
                             ms(t_ntf), ms(last_ntf), n_ntf, ntf_bytes
        att_ms[n] = ms(t_att); dump_ms[n] = ms(last_ntf)
        if (t_dc >= 0) {
            printf "   disconnect:    %s ms (%s)\n", ms(t_dc), dcr
            down[n] = t_dc; why[n] = dcr; sub(/ \(0x[0-9a-f]+\)/, "", why[n])
        }
        open = 0
    }
    # The time stamp ends the header of a frame; its details are indented. An LE event
    # is named there, under a header "LE Meta Event".
    /^[^ \t]/ && / 20[0-9][0-9]-[0-9][0-9]-[0-9][0-9] [0-9][0-9]:[0-9][0-9]:[0-9][0-9]\.[0-9]+[ \t]*$/ {
        t = ts($NF); htime = substr($NF, 1, 8) "." substr($NF, 10, 3)
        if (open && t_ntf >= 0 && !ntf_done && t - last_ntf > 0.5) ntf_done = 1
        if ($0 ~ /LE Meta Event/) kind = "meta"
        else if ($0 ~ /Disconnect Complete/) { t_dc = t; kind = "dc" }
        else if ($0 ~ /Encryption Change|Encryption Key Refresh/) {
            if (open && t_enc < 0) t_enc = t
            kind = ""
        }
        else if ($0 ~ /ACL Data RX/)             kind = "rx"
        else if ($0 ~ /ACL Data TX/)             kind = "tx"
        else if ($0 ~ /MGMT Event: Device Co/)   kind = "mgmt"
        else kind = ""
        next
    }
    {
        if ($0 ~ /LE (Enhanced )?Connection Complete/) {
            if (open) emit()
            open_seg(); kind = "cc"
            next
        }
        if ($0 ~ /LE Connection Update Complete/) { kind = "cu"; next }
        if ($0 ~ /LE PHY Update Complete/)         { kind = "phy"; next }
        if (!open || kind == "") next
        if (kind == "cc") {
            if (rpa == "") rpa = field($0, "Peer address: ")
            if (rpa_type == "") rpa_type = field($0, "Peer address type: ")
            if ($0 ~ /Connection interval:/) iv = strip(field($0, "Connection interval: "))
            next
        }
        if (kind == "cu") {
            if ($0 ~ /Connection interval:/)
                iv = (iv == "" ? "?" : iv) " -> " strip(field($0, "Connection interval: ")) " @" ms(t) " ms"
            next
        }
        if (kind == "phy") {
            if ($0 ~ /TX PHY:/) phy = "tx " field($0, "TX PHY: ")
            if ($0 ~ /RX PHY:/) phy = phy " / rx " field($0, "RX PHY: ")
            next
        }
        if (kind == "mgmt") {
            if ($0 ~ /LE Address:/ && identity == "") identity = field($0, "LE Address: ")
            next
        }
        if (kind == "dc") { if ($0 ~ /Reason:/) dcr = field($0, "Reason: "); next }
        if ($0 ~ /ATT: /) att($0, kind)
        next
    }
    END {
        if (open) emit()
        # From a disconnect to the next connect. The first one follows a tap.
        printf "\n%-9s %-11s %-10s %-9s %s\n", "connect", "redial gap", "first ATT", "dump", "dropped by"
        for (i = 1; i <= n; i++) {
            if (i == 1 || !((i - 1) in down)) continue
            printf "#%-8d %-11s %-10s %-9s %s\n", i, sprintf("%.2f s", up[i] - down[i - 1]), \
                att_ms[i] " ms", dump_ms[i] " ms", why[i - 1]
        }
    }
    ' "$1"
}

case "${1:-}" in
dig)
    [[ $# -ge 2 ]] || { echo "usage: $0 dig <trace.txt>" >&2; exit 1; }
    digest "$2"
    exit 0
    ;;
cap)
    out="${2:-/tmp/ble-reconnect-$$.txt}"
    ;;
"")
    out="/tmp/ble-reconnect-$(date +%H%M%S).txt"
    ;;
*)
    echo "usage: $0 [cap <trace.txt>]" >&2; exit 1
    ;;
esac

[[ $EUID -eq 0 ]] || { echo "needs root (btmon monitor socket)" >&2; exit 1; }
command -v btmon >/dev/null || { echo "btmon not found" >&2; exit 1; }

snoop="${out%.txt}.snoop"
echo "capturing $HCI -> $out (snoop: $snoop); phone connects/drops now; Ctrl-C to digest"
# Lines, not blocks of 4 KiB: `dig` works on a file that still grows.
stdbuf -oL btmon -T -i "$HCI" -w "$snoop" >"$out" &
mon=$!
trap 'kill "$mon" 2>/dev/null || true; wait "$mon" 2>/dev/null || true' INT TERM
wait "$mon" || true
echo "--- digest"
digest "$out"
