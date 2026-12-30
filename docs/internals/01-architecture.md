# Architecture

The decisions on this page are **fixed** — they're the load-bearing constraints
the rest of the codebase is built to satisfy. `CLAUDE.md § Architecture decisions
(fixed)` is the canonical record; this page is the walk-through.

## The fixed decisions

| Decision | Value | Why |
|----------|-------|-----|
| Language | C++20 | |
| Build | CMake ≥ 3.21 | |
| Qt | 6.5+ (developed on 6.8) | |
| License | MIT | |
| Engine | `QQmlEngine` (V4) | Not `QJSEngine` — the `QQmlEngine` gives the `Qt` namespace, `qmlRegisterType`, and property bindings for free. Not `QQmlApplicationEngine` — that pulls QtQuick assumptions and a heavier startup. |
| Binary links | **only `Core` + `Qml`** | Zero marginal footprint on a device already shipping Qt6 QML. Other Qt modules are linked only by the optional dlopen'd `Qore.*` plugins, never by the binary. Verify with `readelf -d ./build/qorejs`; `ldd` also shows `libQt6Network`, which Qt Qml needs itself. |

**The design principle, from a builder's angle.** *The JS API surface is Qt's API
surface.* There is no Python/Node-style renaming layer. A binding's job is only to
make an existing Qt class **reachable and constructable** from V4 — add the
`Q_INVOKABLE` constructor Qt lacks, re-expose the methods V4 can't see, mirror the
enums that have no inheritance path to the wrapper. Anything beyond that (a nicer name, a convenience
method) is out of scope; Qt's own documentation is the manual. See
[Adding a binding](02-adding-a-binding.md).

## Source layout

Two roots, each target self-contained:

- **`lib/`** — libraries and QML plugins. Each subdir owns its `CMakeLists.txt`
  and globs its own sources (`CONFIGURE_DEPENDS`).
- **`app/`** — the two executables (`qorejs`, `qoreml`).

The top-level [`CMakeLists.txt`](../../CMakeLists.txt) is thin: it wires the
subdirs with `add_subdirectory` (libraries before the apps that consume them) and
declares the `QOREJS_BUILD_*` options. Dependencies form a **DAG — no cycles.**

## The dependency DAG

```
app/qorejs ──▶ qore-runtime (STATIC)
                   ├──▶ qt-bindings (STATIC) ──▶ qore-core  (libqore-core.so, SHARED)
                   └──▶ qore-core
                   (+ Qt6::Core, Qt6::Qml)

app/qoreml ──▶ Qt6::Core, Qt6::Qml            (NO qorejs libs at all)

QML plugins — dlopen'd off the import path, linked by NO binary:
  tui-module      ──▶ Qt6::Core, Qt6::Qml, ${YOGA_LIBRARY}
  tuiqml-module   ──▶ (pure QML — imports Tui)
  qore-qml-module ──▶ Qt6::Core, Qt6::Qml              (zero qore-core)
  log-module      ──▶ qorelog (libqorelog.so), Qt6::Qml          (zero qore-core)
  log-net-module  ──▶ qorelog-net (libqorelog-net.so), Qt6::Qml  (zero qore-core)
  logview-module  ──▶ (pure QML — imports Tui + Log)
  wui-module      ──▶ Qt6::Core, Qt6::Qml              (zero qore-core)
  cliweb-module   ──▶ (pure QML — imports Wui)
  qore-network-module ──▶ qore-core, Qt6::Network
  qore-sql-module     ──▶ qore-core, Qt6::Sql
  qore-dbus-module    ──▶ qore-core, Qt6::DBus
  qore-serial-module  ──▶ qore-core, Qt6::SerialPort
  qore-httpserver-module ──▶ qore-core, Qt6::HttpServer, Qt6::WebSockets, Qt6::Network
  qore-bluetooth-module  ──▶ qore-core, Qt6::Bluetooth, Qt6::DBus
  qore-jlink-module      ──▶ qore-core, Qt6::Network
  qore-lognet            ──▶ qorelog-net, Qt6::Qml     (zero qore-core)
```

Three layers, three roles:

- **`app/qorejs`** is the only target that knows *both* `libqore-core.so` and
  `qt-bindings`, tying them onto a `QQmlEngine` via
  [`installRuntimeOn`/`makeRuntime`](04-runtime-and-events.md). It links
  `qore-runtime` and nothing else.
- **`qore-runtime`** (STATIC) holds the **host machinery** — timers, require/ESM
  loaders, worker, runners, exit, signal handler, the native dlopen loader. This
  never ends up in a plugin (it's absent under `qoreml`/stock `qml`).
- **`qt-bindings`** (STATIC) holds the in-binary Core+Qml wrappers; it links
  `qore-core`.

## `libqore-core.so` — the plugin contract

`libqore-core.so` is a **SHARED** library, and that is deliberate. It is *the one
qorejs surface a dlopen'd `Qore.*` plugin is allowed to touch*:

| File | Exposes |
|------|---------|
| `event-tracker.{h,cpp}` | `EventTracker` — the async refcount driving auto-quit ([events](04-runtime-and-events.md)). |
| `promise.{h,cpp}` | `signalToPromise` (`installPromise`) + the tracker bridge. |
| `hard-exit.h` | header-only sentinel for synchronous terminal abort ([exit](04-runtime-and-events.md#exit--two-kinds)). |
| `js-call.{h,cpp}` | `evaluateJs`/`importJs`/`JsCaller` — run JS from C++ and learn whether it returned or threw. |
| `js-args.{h,cpp}` | Checks and conversions of script arguments that the bindings share. |
| `accept-guard.h` | Keeps a listening server going when the process is out of files. |
| `gc-pin.{h,cpp}` | `GcPin` — keeps a binding object with a live resource from the GC, and deletes it after its engine. `KeepAlive` — the same, and retains the tracker. |
| `js-io-device.h` | `JsIoDevice` — the `QIODevice.*` open-mode enum mirror. |
| `register-util.{h,cpp}` | `copyEnumsToJsValue()` — patches `Q_ENUM`s onto singletons. |

`js-io-device` + `register-util` are the former `qt-bindings-base`, absorbed here
so the in-binary bindings and every plugin entrypoint share **one copy**.

Why SHARED and not STATIC: a plugin `.so` **links** `libqore-core.so` rather than
embedding its objects, so there is **one** `EventTracker` type and **one** copy of
the shared state at runtime — the tracker a plugin retains is the same tracker the
host's auto-quit reads. A static copy in each plugin would give every `.so` its
own disconnected accounting. Because its only dependencies are Qt Core+Qml,
`libqore-core.so` loads in any host.

**Host machinery deliberately does *not* live here.** A plugin must never reach
`require`, the worker, or the runners — those are `qore-runtime`, above the
contract line. The only qorejs pointer that crosses the plugin boundary is
`EventTracker*` (handed to the plugin's entrypoint — see [Plugins](03-plugins.md)).

## See also

- [`CMakeLists.txt`](../../CMakeLists.txt) — the DAG in `add_subdirectory` form.
- [`lib/qore-core/`](../../lib/qore-core/) — the contract's implementation.
- `CLAUDE.md § Architecture decisions (fixed)` — the canonical record.
