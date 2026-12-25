#!/usr/bin/env bash
# LE Coded probe for the BLE state-seam link (plans/027-wui-local-home.md §8.3).
#
# Web Bluetooth has no PHY control and Chromium connects on 1M. This asks the
# controller to move a LIVE link to LE Coded from the device side (HCI LE Set
# PHY) and reports what the link ends up on — whether the phone's stack accepts
# a peer-initiated PHY update is the open question.
#
#   sudo scripts/ble-phy-probe.sh [hciN] [address] [S2|S8|any]
#
# Run while the phone is linked (e.g. `--serve-state ... --ble`, page in
# Chrome). Without an address the first LE link on the adapter is used.
# Needs root (raw HCI) and the deprecated hcitool + btmon (bluez / bluez-hcidump).
# PHY codes: 1 = 1M, 2 = 2M, 3 = Coded.
set -euo pipefail
HCI="${1:-hci0}"
ADDR="${2:-}"
CODING="${3:-any}"

[[ $EUID -eq 0 ]] || { echo "needs root (raw HCI commands)" >&2; exit 1; }
command -v hcitool >/dev/null || { echo "hcitool not found" >&2; exit 1; }

# "< LE AA:BB:CC:DD:EE:FF handle 64 state 1 lm PERIPHERAL"
line=$(hcitool -i "$HCI" con | grep -E "LE ${ADDR:-[0-9A-F:]+} handle" | head -1 || true)
[[ -n "$line" ]] || { echo "no LE link on $HCI${ADDR:+ to $ADDR}" >&2; exit 1; }
addr=$(awk '{print $3}' <<<"$line")
handle=$(sed -E 's/.*handle ([0-9]+).*/\1/' <<<"$line")
lo=$(printf '0x%02x' $((handle & 0xff)))
hi=$(printf '0x%02x' $((handle >> 8)))
echo "link: $addr handle $handle on $HCI"

name() { case "$1" in 01) echo 1M;; 02) echo 2M;; 03) echo Coded;; *) echo "?($1)";; esac; }

# LE Read PHY (OGF 0x08, OCF 0x0030). Command Complete payload:
# ncmd opcode(2) status handle(2) tx_phy rx_phy -> the last two bytes.
read_phy() {
    local out bytes
    out=$(hcitool -i "$HCI" cmd 0x08 0x0030 "$lo" "$hi")
    bytes=$(grep -A2 'HCI Event: 0x0e' <<<"$out" | tail -n +2 | tr -s ' \n' ' ')
    read -r -a b <<<"$bytes"
    local n=${#b[@]}
    if [[ $n -lt 2 || "${b[3]:-ff}" != "00" ]]; then
        echo "LE Read PHY failed: $bytes"
        return 1
    fi
    echo "tx $(name "${b[$((n - 2))]}") / rx $(name "${b[$((n - 1))]}")"
}

echo "before: $(read_phy)"

case "$CODING" in
    S2) opt=0x01;; S8) opt=0x02;; *) opt=0x00;;
esac

log=$(mktemp)
btmon >"$log" 2>&1 &
mon=$!
sleep 0.5
# LE Set PHY (OCF 0x0032): handle(2) all_phys tx_phys rx_phys phy_options(2).
# all_phys 0 = both preferences given; 0x04 = Coded only.
hcitool -i "$HCI" cmd 0x08 0x0032 "$lo" "$hi" 0x00 0x04 0x04 "$opt" 0x00 >/dev/null
sleep 3
kill "$mon" 2>/dev/null || true
wait "$mon" 2>/dev/null || true

if grep -q 'LE PHY Update Complete' "$log"; then
    echo "event: LE PHY Update Complete"
    grep -A4 'LE PHY Update Complete' "$log" | grep -E 'Status|TX PHY|RX PHY' | sed 's/^ */  /'
else
    echo "event: no PHY update (the peer refused, ignored, or kept the PHY)"
    grep -E 'Set PHY|Status:' "$log" | head -4 | sed 's/^ */  /'
fi
rm -f "$log"
echo "after:  $(read_phy)"
