#!/usr/bin/env bash
# Build against Homebrew's Qt, always the newest, and run the test suite and smoke.sh on that:
#   packaging/ci-homebrew.sh [build folder]      # default: build-homebrew
# On Debian or Ubuntu, as a user who has Homebrew and may use sudo for what is missing of the
# tools of the tests. It installs Qt in Homebrew.
set -euo pipefail
cd "$(dirname "$0")/.."
build=$(realpath -m "${1:-build-homebrew}")
brew=$(command -v brew || echo /home/linuxbrew/.linuxbrew/bin/brew)
prefix=$("$brew" --prefix)

export HOMEBREW_NO_ENV_HINTS=1
"$brew" install --quiet cmake ninja \
    qtbase qtdeclarative qthttpserver qtserialport qtwebsockets qtconnectivity
"$brew" list --versions qtbase qtdeclarative

tools=(g++ dbus dbus-daemon libglib2.0-bin python3-dbus python3-gi gir1.2-glib-2.0
       bsdutils bsdextrautils procps bc curl openssl patch socat)
if ! dpkg -s "${tools[@]}" >/dev/null 2>&1; then
    sudo apt-get -qq update
    sudo apt-get -qq -y install --no-install-recommends "${tools[@]}"
fi

# Only these two of Homebrew's bin/: its python3 does not have the modules of the system's.
mkdir -p "$build/tools"
ln -sf "$prefix/bin/cmake" "$prefix/bin/ninja" "$build/tools/"
export PATH="$build/tools:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

[[ -f $build/yoga/VERSION ]] || packaging/yoga.sh "$build/yoga"
cmake -G Ninja -B "$build" -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_PREFIX_PATH="$prefix;$build/yoga" -DCMAKE_INSTALL_PREFIX="$build/installed"
cmake --build "$build"

# Homebrew's libdbus looks for the system bus in Homebrew's own var/, where nothing listens.
[[ -S /run/dbus/system_bus_socket ]] && export DBUS_SYSTEM_BUS_ADDRESS=unix:path=/run/dbus/system_bus_socket
QOREJS_BIN="$build/qorejs" dbus-run-session -- tests/run-tests.sh
cmake --install "$build" >/dev/null
PATH="$build/installed/bin:$PATH" packaging/smoke.sh
