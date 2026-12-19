#!/usr/bin/env bash
# Static checks on a built .deb, for any architecture:
#   packaging/check-deb.sh qorejs_<version>_<arch>.deb
# Fails on a build-tree path in a RUNPATH, an unstripped ELF file, a linked
# library no Depends/Recommends entry covers, or an ELF architecture that is
# not the package's. Needs dpkg-dev, binutils, file.
set -euo pipefail

deb=$(realpath "$1")
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
dpkg-deb -x "$deb" "$root"

arch=$(dpkg-deb -f "$deb" Architecture)
case "$arch" in
    amd64) machine='x86-64' ;;
    arm64) machine='ARM aarch64' ;;
    armhf) machine='ARM, EABI5' ;;
    *) echo "unknown architecture: $arch" >&2; exit 1 ;;
esac
declared=$(dpkg-deb -f "$deb" Depends Recommends)

# soname -> the package that ships it (Debian names); libraries we ship: none.
package_of() {
    case "$1" in
        libc.so.6|libm.so.6|ld-linux*) echo libc6 ;;
        libstdc++.so.6) echo libstdc++6 ;;
        libgcc_s.so.1) echo libgcc-s1 ;;
        libQt6Core.so.6) echo libqt6core6t64 ;;
        libQt6*.so.6) local n=${1#libQt6}; n=${n%.so.6}; echo "libqt6${n,,}6" ;;
        *) echo "$1" ;;
    esac
}

fail=0
bad() { echo "FAIL: $*" >&2; fail=1; }

count=0
while IFS= read -r f; do
    info=$(file -b "$f")
    [[ $info == ELF* ]] || continue
    count=$((count+1))
    rel=${f#"$root"}
    [[ $info == *"$machine"* ]] || bad "$rel: not $arch: $info"
    [[ $info == *"not stripped"* ]] && bad "$rel: not stripped"
    dyn=$(readelf -dW "$f")
    while IFS= read -r p; do
        [[ -z $p || $p == '$ORIGIN'* ]] || bad "$rel: RUNPATH entry $p"
    done < <(sed -n 's/.*R\(UN\)\?PATH.*\[\(.*\)\]/\2/p' <<<"$dyn" | tr ':' '\n')
    while IFS= read -r so; do
        [[ -n $so ]] || continue
        [[ -n $(find "$root" -name "$so" -print -quit) ]] && continue
        pkg=$(package_of "$so")
        grep -qE "(^|[ ,])$(sed 's/[+.]/\\&/g' <<<"$pkg")([ ,]|$)" <<<"$declared" \
            || bad "$rel: needs $so, $pkg is in neither Depends nor Recommends"
    done < <(sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p' <<<"$dyn")
done < <(find "$root" -type f)

(( count > 0 )) || bad "no ELF files in the package"
(( fail == 0 )) && echo "OK: $(basename "$deb"), $count ELF files"
exit "$fail"
