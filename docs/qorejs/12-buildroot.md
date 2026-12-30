# Packaging (Buildroot, Debian)

qorejs is designed for Buildroot-based embedded images. The `qorejs` binary
itself links only Qt **Core** + **Qml**; the optional Qt modules (Network, Sql,
DBus, SerialPort, HttpServer, WebSockets, Bluetooth) are pulled in only by the
`Qore.*` plugins that need them, so an image ships only the Qt libs it uses.

## Versioning — single source of truth

The binary version has one source:

- **CMake** — `project(qorejs ... VERSION x.y.z)` at the top of the root
  `CMakeLists.txt`, injected as `QOREJS_VERSION` (qorejs) / `QOREML_VERSION`
  (qoreml).
- **Buildroot** — `QOREJS_VERSION` in `buildroot/package/qorejs/qorejs.mk` is
  set **manually** (Buildroot can't read CMake). Keep it in sync on release.

Never hardcode a version string elsewhere.

## Optional modules

Each Qt-module plugin is gated by a CMake option (default `ON`) and a matching
Buildroot Kconfig. The `qorejs` binary never *links* these — they're dlopen'd at
runtime via [`require('qore:<name>')`](04-modules.md#the-qorename-scheme) or
`import Qore.<Name>`. Turning one `OFF` simply doesn't build/install the plugin.

| CMake option (default `ON`) | Qt module | Buildroot option (default `y`) |
|------------------------------|-----------|---------------------------------|
| `QOREJS_BUILD_NETWORK` | Qt6::Network | `BR2_PACKAGE_QOREJS_NETWORK` (selects `qt6base` network) |
| `QOREJS_BUILD_SQL` | Qt6::Sql | `BR2_PACKAGE_QOREJS_SQL` (selects `qt6base` sql + sqlite) |
| `QOREJS_BUILD_DBUS` | Qt6::DBus | `BR2_PACKAGE_QOREJS_DBUS` (selects `qt6base` dbus) |
| `QOREJS_BUILD_SERIAL` | Qt6::SerialPort | `BR2_PACKAGE_QOREJS_SERIAL` (selects `qt6serialport`) |
| `QOREJS_BUILD_HTTPSERVER` | Qt6::HttpServer | `BR2_PACKAGE_QOREJS_HTTPSERVER` (selects `qt6httpserver`; Qt HttpServer is under the GPL-3.0) |
| `QOREJS_BUILD_LOGNET` | Qt6::Network + Log | `BR2_PACKAGE_QOREJS_LOGNET` (default `y` with `..._NETWORK`) |
| `QOREJS_BUILD_JLINK` | Qt6::Network | `BR2_PACKAGE_QOREJS_JLINK` (default `n`, host-side debug tool) |
| `QOREJS_BUILD_BLUETOOTH` | Qt6::Bluetooth | `BR2_PACKAGE_QOREJS_BLUETOOTH` (default `n`, selects `qt6connectivity`) |
| `QOREJS_BUILD_EXAMPLES` | — (builds `examples/embed`) | — |

Core and Qml are always needed, and [Yoga](https://www.yogalayout.dev) for the TUI (built
in as a static library; Debian has it as `libyoga-dev`).

## Buildroot

The folder `buildroot/` is an
[external tree](https://buildroot.org/downloads/manual/manual.html#outside-br-custom), and
the package builds the sources around it:

```sh
make BR2_EXTERNAL=/path/to/qorejs/buildroot menuconfig   # "External options"
make
```

Next to `qorejs` it has the packages Buildroot lacks: `yoga`, `qt6httpserver` and
`qt6connectivity` (Qt Bluetooth). The last two are built in the version of Buildroot's own
Qt. Their checksums are for Qt 6.11.3, which is in Buildroot 2026.11; with another version
of Buildroot the download stops with "No hash found" until you add the line from
`https://download.qt.io/archive/qt/<x.y>/<x.y.z>/submodules/<file>.sha256` to the `.hash`
file. If your Buildroot or another external tree already has a package of one of these
names, delete the folder here and its line in `buildroot/Config.in`.

## Debian packages

`cpack` in a build configured with `-DCMAKE_INSTALL_PREFIX=/usr` writes one
`qorejs_<version>_<arch>.deb` with the interpreter and every plugin
(`cmake/packaging.cmake`). Qt Core + Qml are `Depends`; the Qt modules only
plugins need are `Recommends`, so `--no-install-recommends` gives a lean install
in which `require('qore:sql')` etc. throw, naming the missing library. A new
plugin that links another Qt module needs that list extended;
`packaging/check-deb.sh` fails until it is.

| Script (root, clean Debian 13) | Does |
|--------------------------------|------|
| `packaging/ci-build.sh amd64\|arm64\|armhf` | build + static checks + `lintian`, result in `dist/` |
| `packaging/ci-build.sh lean` | build without any plugin, only for the test suite |
| `packaging/ci-test.sh amd64\|arm64\|lean` | the test suite on that build |
| `packaging/ci-install.sh` | install from `dist/`, lean then full, and smoke-test |

`.github/workflows/release.yml` runs them for all three architectures, `ci.yml` the first
three on amd64 for every push to `master`. `packaging/ci-homebrew.sh` is for no package: it
builds against the Qt of Homebrew and runs the test suite, once a week in `homebrew.yml`. `armhf` is
cross-compiled on amd64 (`cmake/toolchain-armhf.cmake`) and smoke-tested under
QEMU only. It is ARMv7: Pi 2 and newer, not Pi 1 / Zero / Zero W.

## qoreml

`qoreml` is the lean sibling host: a minimal `QCoreApplication` + `QQmlEngine`
runner that links **Core + Qml only** — no QtGui/QtQuick, no system bindings, no
JS globals (`argv`, `require`, `setTimeout`, …). It's the lightest way to run a
non-QtQuick `.qml` (e.g. a `Tui` app), and it's what proves the `Tui` / `Qore`
modules are host-agnostic.

```sh
qoreml [-I <dir>]... <file.qml>      # -I adds an import path (repeatable)
```

It finds the modules installed with it at any prefix, honors `$QML_IMPORT_PATH`
and then `-I` (which wins), strips shebangs, and
exits via `Qt.quit()` / `Qt.exit(code)`. It cannot instantiate QtQuick types (no
QPA platform, no QtGui) — by design.

## Release checklist

1. Bump the CMake `VERSION` in the root `CMakeLists.txt` (the single source).
2. Update `QOREJS_VERSION` in `buildroot/package/qorejs/qorejs.mk` (manual —
   Buildroot can't read CMake).
3. `git tag vX.Y <commit>` (a lightweight tag).
4. Push the tag: CI builds the packages into a **draft** GitHub release.
5. Install them on a 32-bit and a 64-bit Raspberry Pi, then publish the draft.

## Notes

- Verify the no-QtQuick link with `ldd build/qorejs` — it should show
  `libQt6Core`, `libQt6Qml` and what that needs itself (`libQt6Network`), never
  `libQt6Gui` / `libQt6Quick`.
- See also: `buildroot/` and the top-level `CMakeLists.txt`.
