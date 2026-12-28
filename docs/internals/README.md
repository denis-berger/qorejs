# qorejs internals

Contributor documentation — how qorejs is built and how to extend it. This suite
is for people **hacking on qorejs itself**: adding a Qt binding, writing a new
`Qore.*` plugin, touching the runtime host or the `Tui` renderer, or finding
their way around the build and test harness.

> If you are **writing scripts** with qorejs, you want the user docs instead:
> the [scripting manual](../qorejs/README.md) and the [`Tui` toolkit](../tui/README.md).

## How this relates to the rest of the repo

qorejs keeps four kinds of writing, deliberately separate:

| Where | What | Audience |
|-------|------|----------|
| `docs/qorejs/`, `docs/tui/`, `docs/wui/` | the API surface — how to write scripts, TUIs and web UIs | users |
| **`docs/internals/`** (here) | how the codebase is built & extended | contributors |
| `CLAUDE.md` | the canonical, terse architecture + roadmap record (each folder has its own part in a `CLAUDE.md` of its own) | agents & maintainers |
| `plans/` | design notes — active explorations and archived (`plans/done/`) work; the **numbered V4-quirk list** cited by code/tests as `quirk #N` is [`plans/014-v4-quirks.md`](../../plans/014-v4-quirks.md) | maintainers |

These internals pages are the **readable, example-driven companion** to
`CLAUDE.md`. Where another file is authoritative — most of all the numbered V4
quirks that source comments reference by number — these pages **link to it**
rather than copy it, so the two can't drift.

## The pages

- **[01 · Architecture](01-architecture.md)** — the fixed decisions, the target
  dependency DAG, and `libqore-core.so` as the plugin contract.
- **[02 · Adding a binding](02-adding-a-binding.md)** — the wrapper-class pattern
  (three styles + singletons), `register-all.cpp`, and a worked example.
- **[03 · The `Qore.*` plugins](03-plugins.md)** — the two-door dlopen model and
  how to add a new optional module.
- **[04 · Runtime & the event model](04-runtime-and-events.md)** — `lib/qore-runtime`,
  `installRuntimeOn` wiring, the `EventTracker` auto-quit model, Worker.
- **[05 · TUI internals](05-tui-internals.md)** — the render pipeline, the terminal
  abstraction, and the `Tui` / `TuiQml` / `LogView` split.
- **[06 · Working with V4](06-v4-quirks.md)** — the JS-engine quirks that shape
  every binding, grouped by theme (the canonical numbered list is `plans/014-v4-quirks.md`).
- **[07 · Build, test & release](07-build-test-release.md)** — CMake, the test
  harness, and the release checklist.

## The codebase at a glance

Two source roots — `lib/` (libraries + QML plugins) and `app/` (executables),
each a self-contained CMake target wired by `add_subdirectory` from the top-level
[`CMakeLists.txt`](../../CMakeLists.txt).

| Dir | Target | Kind | Purpose |
|-----|--------|------|---------|
| `lib/qore-core` | `qore-core` (`libqore-core.so`) | SHARED | The **plugin contract** — the one core surface a `Qore.*` plugin may link (event-tracker, promise, js-call, js-args, hard-exit, gc-pin, js-io-device, register-util, accept-guard). Qt-only. |
| `lib/qt-bindings` | `qt-bindings` | STATIC | In-binary Core+Qml JS wrappers (`QFile`, `QProcess`, …) + `register-all.cpp` (globals) + `register-qml-bindings.cpp` (async QML types). |
| `lib/qore-runtime` | `qore-runtime` | STATIC | The host layer: `installRuntimeOn`/`makeRuntime` + machinery (require/ESM/runner/worker/timers/exit/signals/native loader/repl). |
| `lib/qore-qml` | `qore-qml-module` | QML plugin (`Qore`) | Host-portable stateless singletons `Sys`/`Crypto`/`Bytes`/`Fs`/`Mime`. Zero qore-core. |
| `lib/log` | `qorelog`, `qorelog-net` (`libqorelog*.so`), `log-module`, `log-net-module` | SHARED + QML plugins (`Log`, `Log.Net`) | QoreLog, a logging library that also builds alone. Zero qore-core. |
| `lib/log-view` | `logview-module` | QML plugin (`LogView`) | Pure-QML log viewer over `Tui` + `Log` (no C++). |
| `lib/tui` | `tui-module` | QML plugin (`Tui`) | Terminal widget set + Yoga layout + ANSI renderer. Links Yoga; zero qore-core. |
| `lib/keyed-list` | `keyed-list` | header only | What the `Repeater`s of `Tui` and `Wui` share: entries, keys, which row continues which. |
| `lib/wui` | `wui-module` | QML plugin (`Wui`) | The HTML elements as QML types, and the sync with the browser (`lib/web/wui.js`). Zero qore-core. |
| `lib/cli-web` | `cliweb-module` | QML plugin (`CliWeb`) | Pure-QML view of a command tree in a page, over `Wui`. |
| `lib/tui-qml` | `tuiqml-module` | QML plugin (`TuiQml`) | The default **skin** — pure-QML widget appearances over `Tui`. |
| `lib/qt-bindings/{network,sql,dbus,serial,httpserver,bluetooth,jlink}` | `qore-{name}-module` | QML plugin (`Qore.*`) | Optional dlopen'd bindings. |
| `lib/qt-bindings/lognet` | `qore-lognet` | dlopen'd library | `require('qore:lognet')`, the JS door to `Log.Net`. |
| `app/qorejs` | `qorejs` | executable | The interpreter. Links only `qore-runtime`. |
| `app/qoreml` | `qoreml` | executable | Minimal Core+Qml QML host (no bindings/globals). |
| `app/qorejs-ca` | — | qorejs script | A private CA for the certificates of devices. |

See **[01 · Architecture](01-architecture.md)** for the dependency DAG and the
invariants that keep it acyclic.
