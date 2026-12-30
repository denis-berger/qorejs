#!/usr/bin/env bash
# Yoga, the layout of Tui, as a static library, for a system without a package of it:
#   packaging/yoga.sh <folder> [wrapper]    # then: cmake -DCMAKE_PREFIX_PATH=<folder> ...
# `wrapper` goes before cmake: emcmake, see yoga-wasm.sh.
# Release, checksum and patch are those of the Buildroot package.
set -euo pipefail
out=$(realpath -m "$1") wrapper=${2:-}
cd "$(dirname "$0")/.."
package=$PWD/buildroot/package/yoga
version=$(sed -n 's/^YOGA_VERSION = //p' "$package/yoga.mk")

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
archive=yoga-$version.tar.gz
curl -fsSL -o "$tmp/$archive" "https://github.com/facebook/yoga/archive/v$version/$archive"
sum=$(awk -v name="$archive" '$1 == "sha256" && $3 == name { print $2 }' "$package/yoga.hash")
echo "$sum  $tmp/$archive" | sha256sum --check --quiet

mkdir "$tmp/src"
tar -xzf "$tmp/$archive" --strip-components=1 -C "$tmp/src"
for change in "$package"/*.patch; do
    patch --quiet -d "$tmp/src" -p1 <"$change"
done
# Tui is a shared library, but not for WebAssembly.
[[ $wrapper ]] && shared=OFF || shared=ON
$wrapper cmake -S "$tmp/src" -B "$tmp/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$out" \
    -DCMAKE_POSITION_INDEPENDENT_CODE=$shared >"$tmp/log" || { cat "$tmp/log"; exit 1; }
cmake --build "$tmp/build" -j "$(nproc)" >"$tmp/log" || { cat "$tmp/log"; exit 1; }
cmake --install "$tmp/build" >/dev/null
# For the license page (site/).
cp "$tmp/src/LICENSE" "$out/LICENSE"
echo "$version" >"$out/VERSION"
echo "Yoga $version is in $out"
