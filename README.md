# qorejs

A standalone `#!/usr/bin/env qorejs` interpreter built on Qt6 `QQmlEngine`.

Runs both `.js` and `.qml` scripts. Intended as a Python replacement for
system scripting on embedded Linux (Buildroot targets).

Web interfaces can be QML, too: [try the examples](https://denis-berger.github.io/qorejs/)
in your browser, or read about [Wui](docs/wui/README.md).

See [CLAUDE.md](CLAUDE.md) for the full design.

## Install

Debian 13, Raspberry Pi OS (trixie), or an Ubuntu release with Qt 6.8 or newer:
download the `.deb` for your system from the
[releases page](https://github.com/denis-berger/qorejs/releases), then

```bash
sudo apt install ./qorejs_*_"$(dpkg --print-architecture)".deb
qorejs -e 'console.log(QSysInfo.prettyProductName()); exit(0)'
qorejs -i     # REPL
```

| Package | For |
|---------|-----|
| `amd64` | PC |
| `arm64` | 64-bit Raspberry Pi OS |
| `armhf` | 32-bit Raspberry Pi OS on a Pi 2 or newer. **Not** Pi 1 / Zero / Zero W (ARMv6) |

Go by `dpkg --print-architecture`, not `uname -m`: a 32-bit Raspberry Pi OS often
runs a 64-bit kernel. `--no-install-recommends` leaves out the Qt modules that
only the plugins need (SQL, serial, HTTP server, Bluetooth).

## Build

Needs Qt 6.5+ and `libyoga-dev` (on Debian 13: from `trixie-backports`).


```bash
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
./build/qorejs examples/hello.js
./build/qorejs examples/hello.qml
```

## License

MIT.
