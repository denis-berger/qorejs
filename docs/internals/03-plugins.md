# The `Qore.*` plugins

The optional Qt modules — `Qore.Network`, `Qore.Sql`, `Qore.DBus`, `Qore.Serial`,
`Qore.HttpServer`, `Qore.Bluetooth`, `Qore.JLink` — and the `qore:lognet` door onto the
network log sink (QML: `import Log.Net`, `lib/log/qml-net`) are **not** compiled into the
binary. Each is a self-contained dlopen'd `.so`
shipped beside qorejs. This is the one place the "no plugin/dlopen modules" rule
is reversed, for first-party plugins only (settled in
[`plans/done/013-qt-bindings-modular.md`](../../plans/done/013-qt-bindings-modular.md)).

**Why.** An image should ship only the Qt libs it uses. `Qore.Network` links
`Qt6::Network`; a device that never touches the network switches
`QOREJS_BUILD_NETWORK=OFF` and neither builds nor ships that plugin *or* its Qt
module. The `qorejs` binary links only Core+Qml regardless.

## The two-door pattern

Every plugin is one `.so` with **two independent entry doors**, so it works both
under bare `qoreml`/`qml` and under qorejs:

### Door 1 — QML (`import Qore.<Name>`)

The wrapper headers tag their types with `QML_NAMED_ELEMENT(...)` (dropping the
`Q` prefix — `JsTcpSocket` → `TcpSocket`). `qt_add_qml_module` registers them
automatically, and the QML engine dlopens the plugin when a document writes
`import Qore.Network`. This door is **host-portable** — it needs nothing from
qorejs, so it runs under `qoreml` and the stock `qml` tool too.

### Door 2 — JS (`require('qore:<name>')`)

Each plugin exports a C entrypoint the qorejs `require` loader resolves **by
name**:

```cpp
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker);
```

It builds a namespace object of `Q`-prefixed constructors **without touching the
engine's global object**, wires the auto-quit tracker, and returns the namespace.
The canonical minimal example is
[`serial-entrypoint.cpp`](../../lib/qt-bindings/serial/serial-entrypoint.cpp):

```cpp
extern "C" Q_DECL_EXPORT
QJSValue qorejs_register_module(QQmlEngine* engine, EventTracker* tracker)
{
    JsSerialPort::setTracker(tracker);              // wire the shared tracker

    QJSValue ns = engine->newObject();
    ns.setProperty("QSerialPort",
                   engine->newQMetaObject(&JsSerialPort::staticMetaObject));

    auto* info = new JsSerialPortInfo(engine);      // a singleton
    QQmlEngine::setObjectOwnership(info, QQmlEngine::CppOwnership);
    ns.setProperty("QSerialPortInfo", engine->newQObject(info));
    return ns;
}
```

Note what crosses the boundary: **only `QQmlEngine*` and `EventTracker*`.** The
tracker pointer is why an async plugin binding can keep the *host's* loop alive —
it's the same `EventTracker` (one copy, because `libqore-core.so` is SHARED — see
[Architecture](01-architecture.md#libqore-coreso--the-plugin-contract)). The
entrypoint installs **no globals**, matching `require`'s contract (a missing
plugin throws at the `require` site, not at import).

## The loader

The `qore:` scheme is handled by
[`lib/qore-runtime/native-bindings.{h,cpp}`](../../lib/qore-runtime/native-bindings.h)
(`NativeBindings::load("qore:<name>")`): it finds the plugin `.so` under the
engine's QML import paths, dlopens it, resolves `qorejs_register_module`, calls it
with the engine + tracker, and caches the namespace. `RequireHost`
([`require.cpp`](../../lib/qore-runtime/require.cpp)) routes `qore:`-scheme
requests here, bypassing file resolution. `addHostImportPaths()` (same file) sets
up the search paths, for the host engine and each Worker engine, so workers can
`require('qore:<name>')` too.

## Build gating

Each plugin is gated by a CMake option in the top-level
[`CMakeLists.txt`](../../CMakeLists.txt), default ON:

```
QOREJS_BUILD_NETWORK  QOREJS_BUILD_SQL   QOREJS_BUILD_DBUS  QOREJS_BUILD_SERIAL
QOREJS_BUILD_HTTPSERVER  QOREJS_BUILD_LOGNET  QOREJS_BUILD_JLINK  QOREJS_BUILD_BLUETOOTH
```

`QOREJS_BUILD_JLINK` is worth a note: it can default ON despite SEGGER's
`libjlinkarm.so` being proprietary and rarely installed, because the plugin never
links it — the library is located and dlopen'd at runtime, so its absence is a
runtime fact rather than a build failure. Buildroot still defaults it OFF, since
it is a host-side debugging tool rather than a target runtime feature.

The option gates whether the plugin is **built/installed** and whether its Qt
module is even a `find_package` component — not whether the binary links it (it
never does). Buildroot mirrors these as `BR2_PACKAGE_QOREJS_*`. Tests that need a
plugin declare a `// requires: <name>` directive (`#` in a shell script) so the runner skips them when the
plugin isn't built ([build & test](07-build-test-release.md)).

## Adding a new plugin

Say you're adding `Qore.Widget` over `Qt6::Foo`:

1. **Dir + CMake.** `lib/qt-bindings/widget/CMakeLists.txt` calling
   `qt_add_qml_module` with URI `Qore.Widget`, linking `qore-core` + `Qt6::Foo`.
   Copy the shape from `lib/qt-bindings/serial/CMakeLists.txt`.
2. **Wrappers.** One header pair per Qt class, tagged `QML_NAMED_ELEMENT(Widget)`
   (Door 1). Follow the [binding styles](02-adding-a-binding.md); use the
   tracker-retaining Style C for anything async.
3. **Entrypoint.** `widget-entrypoint.cpp` with `qorejs_register_module`
   (Door 2), building the `Q`-prefixed namespace. Wire `setTracker` for async
   types. Use `serial-entrypoint.cpp` as the template.
4. **Option.** Add `QOREJS_BUILD_WIDGET` + the `find_package` component + the
   guarded `add_subdirectory` in the top-level CMake; add `BR2_PACKAGE_QOREJS_*`
   for Buildroot.
5. **Docs + test.** A row under `docs/qorejs/06-qore-namespace.md § Optional plugin
   modules`, and `tests/test-widget.js` with `// requires: widget`.

## See also

- [`lib/qt-bindings/{network,sql,dbus,serial,httpserver,bluetooth,lognet,jlink}/`](../../lib/qt-bindings/) — the plugins.
- [`lib/qore-runtime/native-bindings.h`](../../lib/qore-runtime/native-bindings.h) — the `qore:` loader.
- [`plans/done/013-qt-bindings-modular.md`](../../plans/done/013-qt-bindings-modular.md) — the design & rationale.
- User-facing: [`docs/qorejs/06-qore-namespace.md`](../qorejs/06-qore-namespace.md).
