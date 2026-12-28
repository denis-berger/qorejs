#!/usr/bin/env bash
# Yoga for WebAssembly. The wasm build finds it there and then has TUI in it, too:
#   source <emsdk>/emsdk_env.sh
#   packaging/yoga-wasm.sh [folder]         # default: build-wasm/yoga, where CMake looks
#   cmake -B build-wasm ...
# Release, checksum and patch are those of the Buildroot package.
set -euo pipefail
cd "$(dirname "$0")/.."
out=$(realpath -m "${1:-build-wasm/yoga}")
package=$PWD/buildroot/package/yoga
version=$(sed -n 's/^YOGA_VERSION = //p' "$package/yoga.mk")
command -v emcmake >/dev/null || { echo "no emcmake: source emsdk_env.sh first" >&2; exit 1; }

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
emcmake cmake -S "$tmp/src" -B "$tmp/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$out" >"$tmp/log" ||
    { cat "$tmp/log"; exit 1; }
cmake --build "$tmp/build" -j "$(nproc)" >"$tmp/log" || { cat "$tmp/log"; exit 1; }
cmake --install "$tmp/build" >/dev/null
# For the license page (site/).
cp "$tmp/src/LICENSE" "$out/LICENSE"
echo "$version" >"$out/VERSION"
echo "Yoga $version is in $out"
