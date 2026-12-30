# Logging (`Log`)

`console.log` still works unchanged. The **`Log` plugin** adds what it lacks for
system scripting: per-module **categories**, runtime **level gating**, extra
**sinks** (files, an on-screen viewer), and a queryable **history ring** — all on
top of Qt's own `QLoggingCategory` machinery.

`Log` is a **host-portable plugin** (pure QtCore+Qml, zero qore-core, like
`Tui` / the `Qore` singletons): any QML host — `qorejs`, `qoreml`, stock `qml`
— can `import Log`. In JS mode qorejs also aliases the same singleton to a bare
`Log` global, so JS scripts skip the import.

Underneath is **QoreLog**, a reusable library (`lib/log`): `libqorelog.so`
(Qt Core only — the dispatch state), `libqorelog-net.so` (the network sink),
and the `Log` / `Log.Net` QML modules over them. Plain C++ Qt apps can use it
without QML or qorejs — see [From C++](#from-c-qorelog).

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
| `log.dbg(…)` | Debug | stdout |
| `log.inf(…)` | Info | stdout |
| `log.wrn(…)` | Warning | stderr |
| `log.err(…)` | Error | stderr |

Each takes up to four args, turned into text as `String()` does it and joined with
spaces: an array is `1,2` and an object `[object Object]`, unlike with `console.*`. For
more, build the string in JS. All levels are on until a rule turns them off.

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

As in Qt, the **last rule that matches wins**: put `*.debug=false` before
`net.debug=true`. A rule that is set again moves to the end.

Rules also read from the standard `QT_LOGGING_RULES` env var / Qt config, since
`Log` sits on real `QLoggingCategory` objects. The env var beats `setRules()`: with
`QT_LOGGING_RULES="net.debug=true"` a script cannot turn that off.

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

The file gets one line per record, with date and local time; further lines of a message
are indented, so that only a record begins at the start of a line:

```
[2026-12-24 18:30:00.000] [INF] [net] connected to hostA  @ net.qml:42
```

If a write fails (disk full), the records are lost and `Log` gets one warning.

An unknown level, or a backend with settings that cannot work, is a `TypeError`.

`setFilter(category, minLevel)` keys accept **globs**: `net.*` matches `net.dns`
/ `net.tcp`. Exact keys beat globs; among globs the most specific wins. A backend
gate is **independent** of `setRules` — the chain still writes every record that
passed the source gate; the FileBackend is a filtered *additional* view.

`clearFilters()` drops every rule and restores the accept-all default — filter
rules are additive, so this is the only way to undo one (useful when a backend's
subscription belongs to a transient peer).

`Log.removeBackend(b)` unregisters a backend and destroys it — the counterpart
to `addBackend` when the backend's owner is transient, e.g. a server giving each
connected client its own subscription. Registration took ownership, so this is
the only correct way to drop one; the JS handle is dangling afterwards. A server
that never removes accumulates one dead sink per client it has ever served.

Backends may be **synchronous** (fire inline in the handler) or **deferred**
(coalesced main-thread drain per event-loop turn); a deferred flush fires
`Log.logged` and runs at exit too. A deferred one can get at most 4096 records in one
turn; if there were more, it gets a warning with the number that is missing.

### A backend in JavaScript

`Log.callbackBackend(fn)` is a backend whose sink is a function — the seam for a
transport the C++ backends don't know about (a WebSocket frame, an MQTT publish,
an in-app model):

```js
const cb = Log.callbackBackend(rec => ws.send(JSON.stringify(rec)))
cb.setFilter("default", "off")   // e.g. don't ship this script's own chatter
Log.addBackend(cb)
```

`rec` is a `{ level, category, file, line, time, msg }` object — the
`Log.history()` shape. The callback is **deferred**: it runs on the main thread,
one event-loop turn after the record, batched with its neighbours. A record
logged from inside the callback is skipped rather than fed back to it (a failing
send that warns would otherwise loop forever), and still reaches every other
sink. That holds for all deferred backends, also when two of them log about each
other's records. What the callback only starts, such as a request that fails later, does
not count as inside. When the callback throws, that is a warning in the log, which the
other sinks get.

### Network sink (`NetworkBackend`)

Ships records over the network — to a collector (`mode: "connect"`, default) or
to whoever connects (`mode: "listen"`, a dev box running `nc device 9099`).
Two doors onto the same type:

```js
const { NetworkBackend } = require('qore:lognet')
const nb = new NetworkBackend()
nb.host = "10.0.0.2"; nb.port = 5140
nb.format = "syslog"            // "line" (default), "json" (JSONL), "syslog" (RFC 5424)
nb.setFilter("poll", "wrn")     // the usual per-backend gate
Log.addBackend(nb)
```

```qml
import Log
import Log.Net
NetworkBackend { id: nb; host: "10.0.0.2"; port: 5140; format: "json" }
// Component.onCompleted: Log.addBackend(nb)
```

| Property | Values |
|---|---|
| `host`, `port` | collector (connect) / bind address (listen; empty host = any) |
| `format` | `line`, `json`, `syslog` |
| `facility` | syslog facility token (`local0`..`local7`, `user`, …; default `local0`) |
| `transport` | `tcp` (default) or `udp` (connect mode only) |
| `mode` | `connect` (default) or `listen` |

The connect mode dials lazily; `start()` connects/binds eagerly. Records wait while the
collector is not there (up to 1 MB, then the oldest go and the collector is told how
many), and it is dialled again after 1 s, later up to 30 s. `Log` gets one warning about
it. At `exit()` there is up to a second to send what is left, longer only if the name of
the collector is still being looked up: give an IP address where that matters. With `udp`
nobody knows what arrived.

In listen mode every record is broadcast to all clients; a client may narrow its own
stream by sending a JSON line such as `{"default":"off","filters":{"net":"inf"}}`. There
are at most 32 clients, and one that does not read or sends a line of more than 64 KB is
dropped. Nothing is encrypted and nobody is asked who they are: bind to an address only
where all may read the log.

The sink is deferred (main thread). Examples: `examples/log-net-forward.js`, `log-net-tail.js`,
`log-syslog-forward.js`, `log-net-collector.js`.

(`import Qore.LogNet` no longer exists — use `import Log.Net`;
`require('qore:lognet')` is unchanged.)

## Injecting records from elsewhere

`Log.inject(rec)` is the inverse: it puts a record that did NOT originate in
this process into the dispatch plane — ring, stderr chain, backends, `logged()`
— as if it had been logged here. It takes the same map shape; an unknown or
absent `level` is `dbg`, an absent `time` is stamped now.

```js
Log.inject({ level: "wrn", category: "dev.net", msg: "link down", time: Date.now() })
```

Injection deliberately skips `QLoggingCategory`, so the local source gate does
**not** apply — a remote record already passed the gate of the process that
produced it. Per-backend filters still do. Control characters in it, other than tab and
line break, become `?`: the text ends up on the terminal of this process.

This is how `qorejs --remote-state` surfaces a device's log records locally; see
[Device state over a network](../tui/15-device-state.md#the-log-channel). The
SCREEN seam carries the same channel — `qorejs --serve` with `QOREJS_SERVE_LOG=1`
ships its records to subscribed `--remote-ui` clients over the same WebSocket
(see [TUI over a network](../tui/14-remote.md#the-log-channel)).

## Per-session attribution

A host running several engines — `qorejs --serve` gives every client its own
`Session` — has one process-global `LogCore` behind all of them, so a per-client
log sink needs to know which session a record came from:

`qorejs --serve` does this for you (always, for every session — an on-screen
`LogView` must be scoped whether or not anything subscribed over the wire). A
host embedding `Session` itself wires it the same way:

```js
Log.trackOrigins(true)          // off by default; costs a qApp event filter
session.origin = "peer-7"       // set BEFORE session.load()

const b = Log.callbackBackend(rec => ws.send(JSON.stringify(rec)))
b.setOriginFilter("peer-7")     // this peer's records only
Log.addBackend(b)
```

With tracking on, a record's map carries an extra `origin` key (absent when
empty, so the single-engine shape is unchanged). Inside the session, `Log.origin`
reads that name back — the `Log` singleton is per-engine, so a served document
asking for it gets its own session (empty when tracking is off). That is what
`LogView.originFilter` defaults to. `setOriginFilter` is separate
from the category rules and is **not** cleared by `clearFilters()` — the category
filter is the subscriber's choice, the origin is the host's.

The origin is discovered without the session layer linking against the `Log`
plugin: it is a dynamic property on the session's `QQmlEngine`, read by a qApp
event filter off `qmlEngine(receiver)` before each delivery. Two cases have no
event to be scoped by and get an explicit qApp-level scope instead: direct
`load()`/`evaluate()`/`invoke()` calls (they run in the host's own frame), and
reads from a `QIODevice` passed in as an initial property — a served `Screen`'s
`ttyDevice` is the HOST's socket, so a key handler's records would otherwise be
attributed to the host.

Remaining limit: a record emitted by a session document during an event delivered
to some *other* host-owned object is still attributed to the host, so a per-peer
filter drops it. Under-attribution, never cross-attribution.

## History ring

`Log.history()` snapshots the in-memory ring — an array of
`{ level, category, file, line, time, msg, seq }` records. `seq` counts the records of
the process; `Log.history(n)` gives only those from number `n` on, which is how a viewer
reads just what is new. Useful as a probe, a crash dump, or the data source for a viewer:

```js
for (const r of Log.history())
    print(`[${r.level}] ${r.category}: ${r.msg}`)
```

## Hexdump

`log.hexdump(label, buf[, level])` writes a canonical 16-byte/line dump
(offset | hex | ASCII gutter), gated like a level method — when the category is
below `level`, the buffer is **not even read**. `buf` accepts an `ArrayBuffer`,
a JS `Array` / `Uint8Array` / `Int8Array`, or a string (UTF-8). `level` defaults to
`"dbg"`.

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
to `Log.history()`, refreshed on `Log.onLogged`, level-colored and auto-tailing. It
follows while its end is seen: scroll up to read, `End` follows again.
It composes `Tui` + `Log` with no C++ linkage, so it runs under any Tui host.

```qml
import Tui
import LogView

Screen {
    LogView {
        categoryFilter: "net"    // exact category match ("" = all)
        minLevel: "inf"          // hide below this level
        follow: true             // auto-scroll to newest, while the end is seen
        showTime: false          // show the timestamp column
        // originFilter          // defaults to Log.origin — this session only
    }
}
```

> **On a multi-engine host, a view is scoped to its own session by default.**
> `Log.history()` is the PROCESS-wide ring, so a `LogView` inside a document
> served by `qorejs --serve` would otherwise show every other client's records.
> `originFilter` defaults to `Log.origin` — this engine's session — and a record
> with no origin never matches a non-empty filter. It is inert in a single-engine
> host and whenever origin tracking is off (`Log.origin` is empty then), so
> nothing changes for an ordinary app. Set `originFilter: ""` to deliberately
> watch the whole process.

> **Fullscreen apps must mute the stderr chain.** A raw stderr write corrupts the
> alt-screen. Call `Log.muteChain(true)` so records still reach the ring /
> backends / `LogView` but not the terminal; unmute on teardown. (Making that
> swap automatic is pending the terminal-abstraction work.) An `InlineRegion` needs
> nothing: it shows the messages above itself, and `Log` gets them all the same.

## From C++ (QoreLog)

A Qt app that never touches QML links `QoreLog::Core` and keeps emitting with
the stock Qt macros — QoreLog only adds the dispatch behind them:

```cmake
find_package(QoreLog REQUIRED)                 # COMPONENTS Net for the network sink
target_link_libraries(app PRIVATE QoreLog::Core)
```

```cpp
#include <qorelog/file-backend.h>
#include <qorelog/log-core.h>

Q_LOGGING_CATEGORY(lcNet, "net")

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QoreLog::LogCore::installOnce();             // chain behind the current handler
    auto* core = QoreLog::LogCore::instance();
    auto* fb = core->fileBackend("/var/log/app.log");
    fb->setFilter("net.*", QtWarningMsg);         // or the "wrn" string form
    core->addBackend(fb);                         // core owns it from here
    qCInfo(lcNet) << "link up";
    qCInfo(core->category("db")) << "a runtime-named category";
    return app.exec();
}
```

- **One copy per process**: `libqorelog.so` is shared — the app, the `Log` QML
  plugin and `libqorelog-net.so` all reach the same `LogCore`, so a mixed
  C++/QML app gets one ring and one handler chain.
- `QoreLog::NetworkBackend` (`<qorelog/network-backend.h>`, `QoreLog::Net`) is
  configured through its Qt properties (`setProperty("port", 5140)`).
- Session attribution (`setTrackOrigins`) uses the qApp `logOriginScope`
  property; per-engine attribution needs an origin resolver
  (`LogCore::setOriginResolver`), which the `Log` QML module installs.
- In-tree builds get it via `add_subdirectory(lib/log)`; standalone
  `cmake -S lib/log` builds/installs the package (`QORELOG_BUILD_QML`,
  `QORELOG_BUILD_NET`, `QORELOG_BUILD_TESTS`). Library README (build, CMake
  use, C++/QML quickstarts): [`lib/log/README.md`](../../lib/log/README.md).
  C++ examples in `lib/log/examples/`: `consumer` (file sink), `custom-backend`
  (subclass `LogBackend`), `network` (`NetworkBackend`), `qml-app`
  (`QQmlEngine` + `import Log`, one shared ring).

## Notes

- `Log` is host-portable — under `qoreml` / `qml`, reach it via `import Log`
  (no bare global). In qorejs JS mode, `Log` is a bare global too.
- Records returned by `history()` follow the `QStringList`/`QVariantList` caveat
  — see [Binary data](10-binary-data.md).
- See also: `examples/log.js`, `lib/log/examples/qml/log.qml`,
  `examples/log-net-*.js`, `examples/log-syslog-forward.js`.
