#!/usr/bin/env bash
# Build the release package for one architecture, as root in a clean Debian 13
# container (it installs packages and writes build-<arch>/ + dist/):
#   packaging/ci-build.sh amd64|arm64|armhf|lean
# amd64 / arm64 build natively and run the test suite; armhf (ARMv7) is
# cross-compiled on amd64, so only packaging/smoke.sh covers it, under QEMU.
# lean is for the test suite only: no plugin, but the programs of examples/embed.
set -euo pipefail
cd "$(dirname "$0")/.."
arch=$1
host=$(dpkg --print-architecture)
export DEBIAN_FRONTEND=noninteractive

# Yoga (linked statically into Tui) is only in backports for Debian 13.
echo 'deb http://deb.debian.org/debian trixie-backports main' \
    >/etc/apt/sources.list.d/backports.list

suffix=
cmake_args=()
tools=(cmake ninja-build dpkg-dev file lintian)
if [[ $arch == "$host" || $arch == lean ]]; then
    tools+=(g++)
elif [[ $arch == armhf && $host == amd64 ]]; then
    dpkg --add-architecture armhf
    suffix=:armhf
    # The native -dev packages bring the CMake files of the host's moc & co.
    tools+=(g++-arm-linux-gnueabihf qt6-base-dev qt6-declarative-dev)
    cmake_args+=(-DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-armhf.cmake)
else
    echo "cannot build $arch on $host" >&2
    exit 1
fi
libs=(qt6-base-dev qt6-declarative-dev libyoga-dev)
if [[ $arch == lean ]]; then
    cmake_args+=(-DQOREJS_BUILD_EXAMPLES=ON)
    for plugin in NETWORK SQL DBUS SERIAL HTTPSERVER LOGNET JLINK BLUETOOTH; do
        cmake_args+=("-DQOREJS_BUILD_$plugin=OFF")
    done
else
    libs+=(qt6-serialport-dev qt6-httpserver-dev qt6-websockets-dev qt6-connectivity-dev)
fi

apt-get -qq update
apt-get -qq -y install --no-install-recommends "${tools[@]}" "${libs[@]/%/$suffix}"

build=build-$arch
cmake -G Ninja -B "$build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
      -DQOREJS_BUILD_EXAMPLES=OFF "${cmake_args[@]}"
cmake --build "$build"
[[ $arch == lean ]] && exit

(cd "$build" && cpack)
mkdir -p dist
cp "$build"/qorejs_*_"$arch".deb dist/
packaging/check-deb.sh dist/qorejs_*_"$arch".deb
lintian --fail-on error dist/qorejs_*_"$arch".deb
