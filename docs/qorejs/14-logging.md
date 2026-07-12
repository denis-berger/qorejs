# Logging (`Log`)

`console.log` still works unchanged. The **`Log` plugin** adds what it lacks for
system scripting: per-module **categories**, runtime **level gating**, extra
**sinks** (files, an on-screen viewer), and a queryable **history ring** — all on
top of Qt's own `QLoggingCategory` machinery.

`Log` is a **host-portable plugin** (pure QtCore+Qml, zero qore-core, like
`Tui` / the `Qore` singletons): any QML host — `qorejs`, `qoreml`, stock `qml`
— can `import Log`. In JS mode qorejs also aliases the same singleton to a bare
`Log` global, so JS scripts skip the import.

```js
const net = Log.get("net")           // a per-category logger
net.inf("bringing up network layer") // Info  → stdout
net.wrn("retrying handshake", 2)     // Warning → stderr (args space-joined)
```

```qml
import QtQml
import Log
QtObject { Component.onCompleted: Log.get("net").inf("started from QML") }
```

Constructing the singleton (first access, or the `import`) installs the message
handler **once**, chaining to the host's existing one — so `console.*` routing is
preserved and `Log` records flow through the same handler.

## Loggers & levels

`Log.get(name)` returns (and caches) a logger for a dotted category name. Four
levels, mapping to Qt's message types:

| Method | Level | Default sink |
|--------|-------|--------------|
| `log.dbg(…)` | Debug | stderr (gated **off** by default) |
| `log.inf(…)` | Info | stdout |
| `log.wrn(…)` | Warning | stderr |
| `log.err(…)` | Error | stderr |

Each takes up to four args, space-joined via the same stringify QML `console.*`
uses. For more, build the string in JS.

### Lazy messages

If the **first** arg is a function, it's called **only after the level gate
passes**, and its return (a string, or an array joined) becomes the message. So
an expensive message costs nothing when its category is gated off:

```js
db.dbg(() => "connected to " + expensive())   // expensive() runs only if db.debug is on
```

## Gating

Levels are gated per category with `QT_LOGGING_RULES`-style rules, accumulated:

```js
Log.setRules("db.debug=false")     // silence db debug
Log.setRules("db.debug=true")      // …flip it back at runtime
Log.setRules("net.info=false;db.debug=true")   // multiple, ';'-separated
```

Rules also read from the standard `QT_LOGGING_RULES` env var / Qt config, since
`Log` sits on real `QLoggingCategory` objects.

## Sinks (backends)

The implicit sink is the **stderr/stdout chain** (the host's handler). Add more
with `Log.addBackend(b)`; each backend is a **second, independent gate** on top
of the source rules.

```js
const fb = Log.fileBackend("/var/log/app.log")  // append-mode FileBackend
fb.setFilter("net.*", "wrn")   // per-backend: only net.* warnings+ reach the file
fb.setDefaultLevel("dbg")      // categories with no filter: accept everything
Log.addBackend(fb)             // takes ownership (process lifetime)
```

`setFilter(category, minLevel)` keys accept **globs**: `net.*` matches `net.dns`
/ `net.tcp`. Exact keys beat globs; among globs the most specific wins. A backend
gate is **independent** of `setRules` — the chain still writes every record that
passed the source gate; the FileBackend is a filtered *additional* view.

Backends may be **synchronous** (fire inline in the handler) or **deferred**
(coalesced main-thread drain per event-loop turn); a deferred flush fires
`Log.logged` and runs on `aboutToQuit` at exit.

## History ring

`Log.history()` snapshots the in-memory ring — an array of
`{ level, category, file, line, time, msg }` records. Useful as a probe, a crash
dump, or the data source for a viewer:

```js
for (const r of Log.history())
    print(`[${r.level}] ${r.category}: ${r.msg}`)
```

## Hexdump

`log.hexdump(label, buf[, level])` writes a canonical 16-byte/line dump
(offset | hex | ASCII gutter), gated like a level method — when the category is
below `level`, the buffer is **not even read**. `buf` accepts an `ArrayBuffer`,
a JS `Array` / `Uint8Array`, or a string (UTF-8). `level` defaults to `"dbg"`.

```js
Log.get("wire").hexdump("frame", buf, "dbg")
```

## File → category inference

A `console.log` with no explicit category is tagged by the **emitting `.qml`
file** (QML fills `QMessageLogContext` even in Release builds — C++ `qC*` does
not). So records from `net.qml` land under a `net`-derived category without any
`Log.get` call.

## `LogView` — on-screen viewer

`LogView` (`import LogView`) is a **pure-QML** Tui widget — a `ScrollView` bound
to `Log.history()`, refreshed on `Log.onLogged`, level-colored and auto-tailing.
It composes `Tui` + `Log` with no C++ linkage, so it runs under any Tui host.

```qml
import Tui
import LogView

Screen {
    LogView {
        categoryFilter: "net"    // exact category match ("" = all)
        minLevel: "inf"          // hide below this level
        follow: true             // auto-scroll to newest
        showTime: false          // show the timestamp column
    }
}
```

> **Fullscreen apps must mute the stderr chain.** A raw stderr write corrupts the
> alt-screen. Call `Log.muteChain(true)` so records still reach the ring /
> backends / `LogView` but not the terminal; unmute on teardown. (Making that
> swap automatic is pending the terminal-abstraction work.)

## Notes

- `Log` is host-portable — under `qoreml` / `qml`, reach it via `import Log`
  (no bare global). In qorejs JS mode, `Log` is a bare global too.
- Records returned by `history()` follow the `QStringList`/`QVariantList` caveat
  — see [Binary data](10-binary-data.md).
- See also: `examples/log.js`, `examples/log.qml`, `examples/logrun.js`.
