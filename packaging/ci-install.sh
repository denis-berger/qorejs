#!/usr/bin/env bash
# Install dist/*.deb in a clean Debian 13 container, as root, and smoke-test it:
# first Core+Qml only, then with every recommended Qt module.
set -euo pipefail
cd "$(dirname "$0")/.."
export DEBIAN_FRONTEND=noninteractive
deb=$(realpath dist/qorejs_*_"$(dpkg --print-architecture)".deb)

apt-get -qq update
apt-get -qq -y install --no-install-recommends "$deb"
packaging/smoke.sh --lean

apt-get -qq -y purge qorejs
apt-get -qq -y install "$deb"
packaging/smoke.sh
