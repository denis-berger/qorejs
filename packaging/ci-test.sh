#!/usr/bin/env bash
# Run the test suite against build-<arch>/ left by ci-build.sh, as root in the
# same container: packaging/ci-test.sh amd64|arm64
set -euo pipefail
cd "$(dirname "$0")/.."
build=build-$1
export DEBIAN_FRONTEND=noninteractive
apt-get -qq -y install --no-install-recommends \
    qml6-module-qtqml libqt6sql6-sqlite libglib2.0-bin bsdutils bsdextrautils procps bc curl openssl socat \
    dbus dbus-daemon python3-dbus python3-gi gir1.2-glib-2.0

# Some tests name ../build/qorejs instead of taking $QOREJS_BIN.
[[ -e build ]] || ln -s "$build" build

QOREJS_BIN="$PWD/$build/qorejs" dbus-run-session -- tests/run-tests.sh
