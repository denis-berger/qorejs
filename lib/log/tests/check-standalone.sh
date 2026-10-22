#!/usr/bin/env bash
# QoreLog package check (plans/done/log-library.md §9 steps 4–5): configure lib/log
# ALONE against the system Qt, build, run the native QtTest suite (ctest),
# install to a temp prefix, then build and run every examples/ app through
# find_package(QoreLog). Not run by
# tests/run-tests.sh (it is a second full build); run it by hand or in CI.
set -euo pipefail
here="$(cd "$(dirname "$0")/.." && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

cmake -S "$here" -B "$work/build" -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCMAKE_INSTALL_PREFIX="$work/prefix" >/dev/null
cmake --build "$work/build" -j >/dev/null
ctest --test-dir "$work/build" --output-on-failure
cmake --install "$work/build" >/dev/null

cmake -S "$here/examples" -B "$work/examples" \
      -DCMAKE_PREFIX_PATH="$work/prefix" >/dev/null
cmake --build "$work/examples" -j >/dev/null
"$work/examples/consumer/qorelog-consumer" "$work/out.log"
"$work/examples/custom-backend/qorelog-custom-backend" >/dev/null
"$work/examples/network/qorelog-network" >/dev/null
"$work/examples/qml-app/qorelog-qml-app" >/dev/null

# The installed QML plugins must find libqorelog inside the prefix.
for so in "$work"/prefix/lib*/qt6/qml/Log/liblog-module.so \
          "$work"/prefix/lib*/qt6/qml/Log/Net/liblog-net-module.so; do
    [[ -f "$so" ]] || continue
    if ldd "$so" | grep -q 'libqorelog.*not found'; then
        echo "FAIL: $so cannot resolve libqorelog"; exit 1
    fi
done
echo "OK: standalone QoreLog builds, installs, and links the find_package examples"
