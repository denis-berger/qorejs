#!/usr/bin/env bash
# Yoga for WebAssembly. The wasm build finds it there and then has TUI in it, too:
#   source <emsdk>/emsdk_env.sh
#   packaging/yoga-wasm.sh [folder]         # default: build-wasm/yoga, where CMake looks
#   cmake -B build-wasm ...
set -euo pipefail
command -v emcmake >/dev/null || { echo "no emcmake: source emsdk_env.sh first" >&2; exit 1; }
root=$(realpath "$(dirname "$0")/..")
exec "$root/packaging/yoga.sh" "${1:-$root/build-wasm/yoga}" emcmake
