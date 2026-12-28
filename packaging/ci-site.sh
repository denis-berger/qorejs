#!/usr/bin/env bash
# Build the demo page (site/, plans/034-wui-github-pages.md) and use it in a browser, as
# root in a clean Debian 13 container on amd64:
#   packaging/ci-site.sh [kits]
# The page is in build-wasm/pages/ then. <kits> (default: wasm-kits) keeps the downloads,
# Qt for WebAssembly and Emscripten, for the next time.
set -euo pipefail
cd "$(dirname "$0")/.."
kits=$(realpath -m "${1:-wasm-kits}")
qt=6.8.2            # the tools that run here come from Debian, in the same version
emsdk=3.1.56        # what The Qt Company built that Qt with
aqt=3.3.0
export DEBIAN_FRONTEND=noninteractive

# Yoga is only in backports for Debian 13.
echo 'deb http://deb.debian.org/debian trixie-backports main' \
    >/etc/apt/sources.list.d/backports.list
apt-get -qq update
apt-get -qq -y install --no-install-recommends \
    cmake ninja-build g++ ca-certificates curl patch xz-utils bzip2 python3-venv procps \
    qt6-base-dev qt6-declarative-dev qt6-httpserver-dev qt6-websockets-dev libyoga-dev \
    qml6-module-qtqml chromium

host=$(qmake6 -query QT_VERSION)
host_libs=$(qmake6 -query QT_INSTALL_LIBS)
[[ $host == "$qt" ]] || { echo "Debian has Qt $host by now, this script asks for $qt" >&2; exit 1; }

wasm=$kits/qt/$qt/wasm_singlethread
if [[ ! -e $kits/complete-$qt-$emsdk ]]; then
    rm -rf "$kits"
    mkdir -p "$kits/emsdk"
    python3 -m venv "$kits/aqt"
    "$kits/aqt/bin/pip" -q install "aqtinstall==$aqt"
    "$kits/aqt/bin/aqt" install-qt all_os wasm "$qt" wasm_singlethread -m qtwebsockets -O "$kits/qt"
    curl -fsSL "https://github.com/emscripten-core/emsdk/archive/refs/tags/$emsdk.tar.gz" |
        tar -xz --strip-components=1 -C "$kits/emsdk"
    "$kits/emsdk/emsdk" install "$emsdk"
    "$kits/emsdk/emsdk" activate "$emsdk"
    rm -rf "$kits/emsdk/downloads" "$kits/aqt"
    touch "$kits/complete-$qt-$emsdk"
fi

# The qorejs that drives the browser, with the one plugin it needs for that.
plugins=()
for plugin in NETWORK SQL DBUS SERIAL LOGNET JLINK BLUETOOTH EXAMPLES; do
    plugins+=("-DQOREJS_BUILD_$plugin=OFF")
done
cmake -G Ninja -B build-site -DCMAKE_BUILD_TYPE=Release "${plugins[@]}"
cmake --build build-site

# In a shell of its own: emsdk_env.sh puts another python and node first.
(
    # shellcheck disable=SC1091
    EMSDK_QUIET=1 source "$kits/emsdk/emsdk_env.sh"
    CMAKE_GENERATOR=Ninja packaging/yoga-wasm.sh build-wasm/yoga      # there is no make here
    cmake -G Ninja -B build-wasm -DCMAKE_BUILD_TYPE=Release \
          -DCMAKE_TOOLCHAIN_FILE="$wasm/lib/cmake/Qt6/qt.toolchain.cmake" \
          -DQT_HOST_PATH=/usr -DQT_HOST_PATH_CMAKE_DIR="$host_libs/cmake"
    cmake --build build-wasm
)

grep -q '<html[^>]* data-tui="yes"' build-wasm/pages/index.html || { echo "The page has no TUI" >&2; exit 1; }

# A skipped test ends with 0, too.
QOREJS_BIN="$PWD/build-site/qorejs" QOREJS_WEB_SMOKE=1 tests/tui/test-wasm-site.sh | tee build-site/test.log
grep -qx 'ALL PASS' build-site/test.log
