# Packaging (Buildroot)

qorejs is designed for Buildroot-based embedded images. The `qorejs` binary
itself links only Qt **Core** + **Qml**; the optional Qt modules (Network, Sql,
DBus, SerialPort) are pulled in only by the `Qore.*` plugins that need them, so
an image ships only the Qt libs it uses.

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

| CMake option (default `ON`) | Qt module | Buildroot Kconfig (default `y`) |
|------------------------------|-----------|---------------------------------|
| `QOREJS_BUILD_NETWORK` | Qt6::Network | `BR2_PACKAGE_QOREJS_NETWORK` (selects `qt6base` network) |
| `QOREJS_BUILD_SQL` | Qt6::Sql | `BR2_PACKAGE_QOREJS_SQL` (selects `qt6base` sql + sqlite) |
| `QOREJS_BUILD_DBUS` | Qt6::DBus | `BR2_PACKAGE_QOREJS_DBUS` (selects `qt6base` dbus) |
| `QOREJS_BUILD_SERIAL` | Qt6::SerialPort | `BR2_PACKAGE_QOREJS_SERIAL` (selects `qt6serialport`) |
| `QOREJS_BUILD_HTTPSERVER` | Qt6::HttpServer | `BR2_PACKAGE_QOREJS_HTTPSERVER` (selects `qt6httpserver`) |
| `QOREJS_BUILD_LOGNET` | Qt6::Network + Log | — (no Kconfig yet; enable via `QOREJS_CONF_OPTS`) |
| `QOREJS_BUILD_JLINK` | Qt6::Network | `BR2_PACKAGE_QOREJS_JLINK` (default `n`, host-side debug tool) |
| `QOREJS_BUILD_BLUETOOTH` | Qt6::Bluetooth | `BR2_PACKAGE_QOREJS_BLUETOOTH` (default `n`, selects `qt6connectivity`) |
| `QOREJS_BUILD_EXAMPLES` | — (builds `examples/embed`) | — |

The package uses Buildroot's `cmake-package` infra (`buildroot/package/qorejs/`),
depends on `qt6base` + `qt6declarative`, and is MIT-licensed.

## qoreml

`qoreml` is the lean sibling host: a minimal `QCoreApplication` + `QQmlEngine`
runner that links **Core + Qml only** — no QtGui/QtQuick, no system bindings, no
JS globals (`argv`, `require`, `setTimeout`, …). It's the lightest way to run a
non-QtQuick `.qml` (e.g. a `Tui` app), and it's what proves the `Tui` / `Qore`
modules are host-agnostic.

```sh
qoreml [-I <dir>]... <file.qml>      # -I adds an import path (repeatable)
```

It honors `$QML_IMPORT_PATH` (applied first) then `-I`, strips shebangs, and
exits via `Qt.quit()` / `Qt.exit(code)`. It cannot instantiate QtQuick types (no
QPA platform, no QtGui) — by design.

## Release checklist

1. Bump the CMake `VERSION` in the root `CMakeLists.txt` (the single source).
2. Update `QOREJS_VERSION` in `buildroot/package/qorejs/qorejs.mk` (manual —
   Buildroot can't read CMake).
3. `git tag vX.Y <commit>` (a lightweight tag).

## Notes

- Verify the no-QtQuick link with `ldd build/qorejs` — it should show only
  `libQt6Core` / `libQt6Qml`, never `libQt6Gui` / `libQt6Quick`.
- See also: `buildroot/package/qorejs/` and the top-level `CMakeLists.txt`.
