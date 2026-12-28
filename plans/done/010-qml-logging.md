# QML logging framework — Zephyr-style logging over QLoggingCategory

> **Status: DONE (closed 2026-10-22).** Leftovers, none with a consumer:
> auto-`muteChain` on a fullscreen LogView (tracked in
> `plans/011-tui-terminal-abstraction.md`), RFC 6587 octet-counting, §9.1/9.2/9.4.
>
> **Implemented.** Slice 1 (dispatch spine + JS-mode logger
> factory), slice 2 (file→category inference + `Log.history()` ring probe),
> `log.hexdump()`, slice 3 (`LogBackend` interface + `FileBackend` +
> per-backend filtering + `timestampMs` on records), slice 4 (**deferred
> flush + `LogView`**), and slice 5 (**`NetworkBackend`** — connect/listen,
> `line`/`json`/`syslog` RFC 5424 formats, per-connection filters) are all
> **implemented** in `lib/log/` + `lib/log-view/` + `lib/qt-bindings/lognet/`
> (commits `60fe47f`, `86b5f31`, `b62fbc0`, `ed01858`, + slice 4), covered by
> `tests/test-log.sh` + `tests/test-log-inference.qml` +
> `tests/tui/test-tui-logview.sh`. **Slice 4 detail:** the handler now posts a
> coalesced main-thread `flushDeferred` (one queued invoke per loop turn, any
> emitting thread) that drains DEFERRED backends (`LogBackend::deferred()==true`)
> and fires a `logged()` change signal; `fanOut` fires only SYNCHRONOUS backends
> (FileBackend) inline as before; `aboutToQuit` drains on exit. `LogView`
> (`lib/log-view/LogView.qml`) is a **pure-QML** viewer composed over
> `Tui.ScrollView` + bound to `Log.history()` via `Log.onLogged` — NOT a C++ Tui
> subclass (that would need cross-plugin C++ linkage against the Tui plugin
> `.so`; a QML composition needs none — Tui renders it, Log feeds it). It filters
> by category + min level and auto-tails. **`originFilter` (2026-07-28)** adds a
> third axis and exists because that binding is to the PROCESS ring: on a host
> running one engine per client (`qorejs --serve`) an unfiltered view shows every
> tenant, which the per-backend origin filter does not cover (a view is not a
> backend). It defaults to `Log.origin` — the singleton is per-engine, so a served
> document reads its own session's name — and is empty, hence inert, in a
> single-engine host or with origin tracking off. See `plans/009-tui-remote.md` §6.4. Under a fullscreen `Screen` the
> implicit stderr chain would interleave raw records into the alt-screen frame,
> so slice 4 adds **`Log.muteChain(true)`** — the app owning the terminal mutes
> the chain (records still reach the ring / backends / LogView, just not stderr);
> the fixtures + demo call it. Making the swap **automatic** when a LogView Screen
> is up remains the §7 terminal-abstraction work. **Wildcard per-backend filters
> are implemented** (`setFilter` accepts a glob key like `js.*` or `*`; `*`
> matches any run incl. dots, exact keys beat globs, most-specific glob wins —
> plan §5.2). **Network backend — DONE, decoupled from remote-ui:** the
> standalone `NetworkBackend` (Zephyr `CONFIG_LOG_BACKEND_NET`-style — serialize
> a record, push over UDP/TCP to a collector/syslog; depends on `Qore.Network`
> sockets only, NOT terminal-aware, usable on a headless box with no TUI) ships
> in the dlopen'd `Qore.LogNet` plugin (`lib/qt-bindings/lognet/`) with all
> three wire formats — `line`, `json`, `syslog` (RFC 5424) — connect + listen
> roles, and per-connection subscription filters (§7.3, all five steps ✅).
> The mode that *selects* a session backend is a remote-ui deliverable (not Log
> work) — see `plans/009-tui-remote.md` §6.4. Its **state-seam half LANDED**
> (2026-07-26): `--serve-state` ships records over the device WebSocket through a
> new `Log.callbackBackend(fn)` (a deferred `LogBackend` whose sink is a JS
> function — a transport the plugin doesn't know needs no new C++), and
> `--remote-state` puts them into the client's own dispatch plane through a new
> `Log.inject(rec)` (the inverse: a record from another process, entering where
> `handler()` does, WITHOUT re-emitting through `QLoggingCategory` — it already
> passed the sender's gate). `LogBackend::clearFilters()` came with it, since
> filter rules are additive and a per-peer subscription must reset. The
> `--remote-ui` (screen-seam) half LANDED too (2026-07-28): records ride the
> SAME WebSocket as the tty stream (a TEXT frame beside the binary), opt-in via
> `QOREJS_SERVE_LOG`, with per-session attribution (`Log.trackOrigins` +
> `LogBackend::setOriginFilter`) so a peer sees only its own session's records
> (see `009-tui-remote.md` §6.4). Other deferred nibbles: auto-`muteChain` on a
> fullscreen LogView (terminal-abstraction §6), RFC 6587 octet-counting, and
> the §9.1/9.2/9.4 design questions (no consumer asking).
>
> First draft specified a from-scratch `LogCore` (own level enum, own module
> table, own C++ macro front-end). Review found that Qt's logging-category
> system already provides the emission half — and dissolves this repo's worst
> deployment problem for it (see §2.1). This revision builds on
> `QLoggingCategory` and keeps only what Qt genuinely lacks as new code.

A structured logging facility for QML/JS/C++ — levels, per-module filtering,
pluggable backends — to replace ad-hoc `console.log`. Modeled on Zephyr's log
subsystem (`LOG_INF`/`LOG_WRN`/per-module levels/deferred backends), adapted
to Qt idioms.

## 1. Design principle — reuse Qt's emission, add only dispatch

This project's founding rule is "the JS API surface is Qt's API surface".
Applied here: **the module/level/filter layer is Qt's `QLoggingCategory`, not
a parallel system.** Qt already ships:

- **C++ front-end**: `Q_LOGGING_CATEGORY(net, "net")` + `qCInfo(net) << ...`
  *is* Zephyr's `LOG_MODULE` + `LOG_INF`, including genuinely-deferred
  formatting (the stream RHS only evaluates if the category level passes) and
  compile-time stripping (`QT_NO_DEBUG_OUTPUT`, per-category default levels).
- **Runtime per-module level table**: `QLoggingCategory::setFilterRules()` —
  plus `QT_LOGGING_RULES` env-var config for free (embedded-friendly).
- **QML front-end**: QtQml's stock `LoggingCategory` element;
  `console.info(cat, "msg")` / `console.warn(cat, ...)` accept it as first
  argument. Per-module leveled QML logging runs today under `qml`/`qoreml`
  with zero new code.
- **Capture point**: `qInstallMessageHandler` sees every record with category,
  level, `file:line` — and `app/qorejs/main.cpp` already installs one
  (V4 quirk #8).

What Qt lacks — the actual new code — is: **multiple simultaneous backends
with per-backend filters, a ring buffer / `LogView`, hexdump, lazy JS args,
attached-cascade module inference for QML, and a plain-JS logger for `.js`
mode.** That set is `Log`, a dispatcher living behind Qt's message handler.

## 2. The two planes

The design splits into an **emission plane** (owned by Qt Core, process-global,
works in every `.so`, every thread, with no engine and no linkage on us) and a
**dispatch plane** (our code, living in exactly one place):

```
 EMISSION PLANE — Qt Core owns it
 ────────────────────────────────────────────────────────────────────────────
  C++ (binary, Tui .so,        QML (any host)              JS mode (qorejs)
  Qore.* plugins)
  Q_LOGGING_CATEGORY(net,…)    LoggingCategory{name:…}     Log.get("net")  [new]
  qCInfo(net) << "…"           console.info(cat, "…")      log.info("…")
       │                            │                           │
       │  ① category gate: per-module level checked AT THE CALL SITE.
       │     Fails → nothing formatted, nothing crosses.
       ▼                            ▼                           ▼
  ──────────────── qt_message_output (libQt6Core.so) ─────────────────
                     the ONE process-wide handler slot
                                    │
 ────────────────────────────────── ▼ ───────────────────────────────────────
 DISPATCH PLANE — LogCore, installed once by whoever owns the process
                                    │
              LogCore::handler(type, context{category,file,line}, msg)
                                    │
               ② thread-safe enqueue → ring buffer (history + pending)
                                    │
               ③ main-thread flush (0-timer / queued invoke)
                                    │
            ┌───────────────┬───────┴────────┬─────────────────┐
            ▼               ▼                ▼                 ▼
      StderrBackend    FileBackend    Tui scrollback      LogView model
      (default; the    (per-backend   (host-registered,   (ring buffer
      current main.cpp  filter)       §7 inversion)        exposed as model)
      routing)
```

The `LogRecord` carries `{QtMsgType, category, file:line, threadId,
timestampNs, msg}` — all supplied by `QMessageLogContext`. C++ and QML records
arrive through the same slot, interleaved by time, indistinguishable.

### 2.1 Why the handler slot matters — the static-lib singleton problem

Every non-plugin lib in this repo is `STATIC` (`qore-core`, `qt-bindings`,
`qore-runtime`); `Tui` and the `Qore.*` bindings are independent dlopen'd
`.so`s. A from-scratch `LogCore` singleton would be statically duplicated into
the binary *and* each plugin — separate module tables, separate ring buffers;
"TUI widgets log to the same core" silently breaks. The fixes (a shared
`libqore-log.so` Buildroot must ship, or a hand-rolled rendezvous) are exactly
what this design avoids: **the emission side needs no linkage at all** (it's
inside `libQt6Core.so`, which everything already shares), and Qt's
one-per-process message-handler slot is itself the dispatch rendezvous —
whoever installs the handler owns dispatch.

### 2.2 Record path (happy path, C++ caller in `tui-module.so`)

```
qCDebug(tuiRender) << "diff frame" << n
 1. category "tui.render" enabled for Debug?      ── in the caller, in the plugin
      no  → return (one branch; args unevaluated — real deferred formatting)
      yes ↓
 2. QMessageLogger formats, calls the installed handler (on the calling thread)
 3. LogCore::handler: mutex-append LogRecord to ring buffer; mark pending;
      if Critical → also write stderr synchronously (immediate mode);
      schedule flush
 4. main thread, next loop turn: drain pending → for each backend:
      backend filter pass? → backend.emitRecord(r)
```

Step 3/4 is Zephyr's deferred logging, and it is also the reentrancy guard: a
log inside `paint()` or a binding touches only the queue, never the terminal
mid-frame.

## 3. Front-ends

### 3.1 C++ — stock Qt, nothing to build

```cpp
Q_LOGGING_CATEGORY(net, "net")            // per-TU, like LOG_MODULE_REGISTER
...
qCInfo(net) << "connected to" << host;    // gated before formatting
qCDebug(net) << expensive();              // RHS not evaluated when gated off
```

Compile-time cutoff: `QT_NO_DEBUG_OUTPUT`, or category default levels
(`Q_LOGGING_CATEGORY(net, "net", QtWarningMsg)`). Runtime + bindings + C++
TUI widgets use this today with zero dependency on `Log`; records only get
*richer handling* once a host installs the dispatcher.

### 3.2 QML — stock `LoggingCategory`, plus optional attached sugar

Works today, host-agnostic, no new code:

```qml
import QtQml

LoggingCategory { id: cat; name: "sensors"; defaultLogLevel: LoggingCategory.Info }
...
console.info(cat, "started")
console.warn(cat, "low battery")
```

The **attached `LOG` type** from the original sketch was meant to survive as
optional sugar — `LOG.module: "sensors"` on an item, then `LOG.INF("started")`
in imperative JS, module inferred from the attachment:

```qml
Item {
    LOG.module: "sensors"        // optional; cascades to children
    Component.onCompleted: {
        LOG.INF("started", a, b)   // module inferred = "sensors"
        LOG.hexdump("frame", buf)  // QByteArray / ArrayBuffer
    }
}
```

**Spike #1 (§8) killed the `LOG.INF(...)` call form on V4/Qt 6.8.** Verified
with a bare `QQmlEngine` + attached-type spike: V4's attached-type wrapper
(`QQmlTypeWrapper`) forwards only value/`QObject*`-typed Q_PROPERTY *reads* to
the attached object — **never methods, slots, or function-valued (`QJSValue`)
properties.** So `LOG.module` reads/writes fine but `LOG.INF` resolves to
`undefined` (as `Q_INVOKABLE` *and* as a `slot` *and* as a `QJSValue`
property). The methods themselves are callable — reached through a
`QObject*`-valued property (`LOG.self.INF(...)`), the slot runs and even sees
the module set declaratively (Qt caches one attached instance per attachee, so
the same-instance module-inference premise holds). But `LOG.self.INF(...)` is
two hops and exposes plumbing — not the sugar we wanted.

What *does* survive: the **`LOG.module:` attached property** (cascade/module
inference works), just not attached-method calls. So the QML front-end is stock
`console.info(cat, …)` for the call, optionally with `LOG.module:` declaring the
subtree's category and a helper resolving it — the ergonomic win is gone but the
model is intact (insight #6). Re-verify with a local attached-type probe under
a proper `qt_add_qml_module` registration if re-checking (the forwarding lives in
`QQmlTypeWrapper::virtualGet`, so declarative vs imperative registration is not
expected to change it).

#### Slice 2 (IMPLEMENTED): basename file-inference

The Zephyr-`LOG_MODULE`-faithful per-file mechanism is now **basename
inference**: a bare `console.info("msg")` in QML arrives in Qt's `"qml"`
category, and `LogCore::inferCategory()` relabels it to the emitting file's
basename (`net.qml` → `"net"`), memoized per file. **Design A from the
shaping conversation** — zero file I/O cost beyond a hash lookup after the
first emit, zero new syntax, fully predictable. The inference function is a
single seam (`file → category`), so the opt-in header-declaration override
(design B, `// log: net`) slots in later without churn if basename proves too
coarse (`main.qml` → `"main"` is a useless-but-harmless bucket; explicit
`console.info(cat,…)` overrides per-call as today).

**The load-bearing constraint — relabel, NOT re-gate.** The category level
gate (`setFilterRules` / `QT_LOGGING_RULES`) fires **pre-handler**, on the
literal `context.category` (`"qml"` for bare QML). By the time `handler()`
infers `"net"`, that gate has already passed. So:

- Inference relabels the record for the **dispatch plane only** — the ring
  buffer, `Log.history()`, the future `LogView` / on-exit dump / per-backend
  filters. That is its job and its value.
- It **cannot** give per-file *level gating*. `Log.setRules("net.info=false")`
  will not silence `console.info` from `net.qml` — the `qml` gate already
  passed it. Re-gating in the handler was considered (check the inferred
  level, suppress on fail) but rejected: it can only ever make things
  *quieter* than the `qml` gate, never louder, which is an asymmetric footgun.

**Two-tier contract (documented):** inference = display organization;
`LoggingCategory` = level control. `qrc:`/`http` URLs carry no filesystem name
and stay `"qml"`; C++ `qC*` and explicit `LoggingCategory` calls carry their
real category and pass through; JS-mode `console.*` (`"default"`) has no usable
file (quirk #35 — only QML populates `context.file`) and is left alone.

`Log.history()` exposes the ring as a list of `{level, category, file, line,
msg}` objects — the future `LogView` data source and the testable probe for
inference. It is a **snapshot**, not a live model (no change notification);
that arrives with the backend/`LogView` slice. Plain indexed loops only from
JS — a `QVariantList` from `Q_INVOKABLE` is a Qt sequence, not a true JS Array
(quirk #10 family).

Had it worked, each call would: resolve module (own `module` → nearest parent
attachment → `.qml` filename from the source URL) → look up / create a runtime
`QLoggingCategory("sensors")` in a name→category registry
(`Q_LOGGING_CATEGORY` is only the compile-time convenience; the class
constructs fine dynamically) → gate → emit through the normal Qt path.

Cascade walk: **QObject parent**, settled — TuiItem's `data` default property
already QObject-parents both visual children and non-visual resources (V4
quirk #27), so the visual and QObject trees coincide for this purpose.

#### Shortening the call (the JS `L = Log.get(...)` idiom in QML)

`console.info(…)` is verbose; the JS `const L = Log.get('net'); L.inf(…)`
brevity ports to QML by holding the logger in a `readonly property var`:

```qml
import Log

QtObject {
    readonly property var L: Log.get("net")   // bind once; explicit category
    Component.onCompleted: { L.inf("started"); L.wrn("low battery", v) }
}
```

`Log.get("net")` returns the registry-cached logger (spike #3); its methods are
callable from QML — singletons are not attached-type wrappers, so the spike-#1
bug does not apply. This is the **explicit-category** path: you named `"net"`,
so no file-inference is involved. Pick per file:

| Approach | Call | Boilerplate | Module from |
|---|---|---|---|
| bare stock | `console.info("msg")` | none | inferred from the `.qml` (spike #2) |
| JS-style alias | `L.inf("msg")` | one `property var` | explicit `"net"` |
| local wrappers | `inf("msg")` | ~4 one-liners | inferred from the `.qml` |

The local-wrapper option (`function inf(){ console.info.apply(console, arguments) }`)
preserves file-inference because the `console.info` call stays lexically in your
`.qml`. Caveat: single-arg wrappers are definitely safe; varargs-via-`.apply`
touching the V4 frame tracker is not spike-#2-confirmed — quick check before
relying on it. **Recommended:** `Log.get()` + `property var` for any module
logged to repeatedly; bare `console.*` for one-offs.

### 3.3 JS mode — a logger factory (new; the flagship mode needs a front-end)

qorejs's primary mode is `.js` scripts, where no attached type can exist (no
QML objects). The `Log` singleton exposes a factory:

```js
const log = Log.get('net');       // returns/creates the "net" category logger
log.inf('connected to', host);
log.dbg(() => `state ${expensive()}`);   // lazy form, see §6.1
log.hexdump('frame', buf);               // IMPLEMENTED — §3.3a below
```

#### §3.3a hexdump (IMPLEMENTED)

`log.hexdump(label, buf, level?)` emits a canonical 16-byte/line dump
(`hexdump -C` style: 8-hex offset | two 8-byte hex groups | ASCII gutter,
`.` for non-printables). Like the level methods it is **gated before
formatting** — when the category is below `level` the buffer is not even read
(the §6.1 deferred-formatting win, applied to a possibly-large buffer). `level`
is `"dbg"` (default — a byte dump is diagnostic) / `"inf"` / `"wrn"` / `"err"`,
each honoring its own gate. `buf` accepts a JS `Array`, a typed array
(`Uint8Array`), a raw `ArrayBuffer` (qorejs's `QByteArray` type — bridges back
via `QJSValue::toVariant()` on Qt 6.8, so `file.readAll()` feeds it directly),
or a string (UTF-8 bytes). Capped at 4096 bytes per dump with a `... (N more
bytes truncated)` note so a runaway buffer can't flood the ring/output. The
dump is a single multi-line `msg`; the chained stderr handler writes it raw
(its trailing `\n` is stripped so the handler's added newline lands once).

`console.log`/`warn`/`error` keep working and need **no redirect**: they
already arrive at the handler under the default category — "console is just a
module" falls out for free (this retires the TUI console-redirect problem;
the InlineRegion scrollback becomes just one backend).

## 4. Feature mapping (Zephyr → here)

| Zephyr | Here |
|---|---|
| `LOG_ERR/WRN/INF/DBG` | `qCCritical/qCWarning/qCInfo/qCDebug` (C++), `console.error/warn/info/debug(cat,…)` or `L.inf/wrn/dbg/err` via `Log.get` (QML, §3.2), `log.inf/wrn/dbg/err` (JS) |
| `LOG_MODULE_REGISTER(name, lvl)` | `Q_LOGGING_CATEGORY(name, "str", lvl)` (C++); `LOG.module` attached or `.qml` filename (QML); `Log.get(name)` (JS) |
| `CONFIG_<MOD>_LOG_LEVEL` (compile) | category default level + `QT_NO_DEBUG_OUTPUT` |
| runtime level set | `QLoggingCategory::setFilterRules` / `QT_LOGGING_RULES` env / `Log.setRules("net.debug=false")` sugar |
| backends (UART/RAM/net/fs) | pluggable sinks: stderr, ring buffer, file, TUI scrollback, `LogView`, network |
| per-backend per-module filter | `backend.setFilter(module, minLevel)` at fan-out |
| `LOG_HEXDUMP_*` | `LOG.hexdump(label, bytes)` / `log.hexdump(...)` |
| deferred logging thread | handler enqueue + main-thread 0-timer flush (§2.2) |
| `LOG_MODE_IMMEDIATE` | Critical records also written to stderr synchronously in-handler |
| color levels | Theme roles (ERR→red, WRN→yellow, …) — only when a TUI backend renders; dispatcher stays color-agnostic |

**Trade-off, accepted:** levels become Qt's four (`Debug/Info/Warning/
Critical`) rather than Zephyr's five — no OFF-vs-ERR distinction beyond
`Fatal`. Zephyr muscle memory survives at the call sites (`LOG.ERR/WRN/INF/
DBG` naming is a skin); the wire type is `QtMsgType`.

**Naming convention (proposed skin — flippable; the wire is `QtMsgType`):**
- **What you type** — `dbg/inf/wrn/err` (3-letter, camelCase) for the JS/QML
  logger methods; C++ keeps stock `qCDebug/qCInfo/qCWarning/qCCritical`.
  Uppercase `DBG/INF/WRN/ERR` aliases are possible if Zephyr fidelity matters,
  but camelCase is the JS/QML convention (uppercase reads as a constant/ctor).
- **What you read** — uppercase tokens `[DBG]/[INF]/[WRN]/[ERR]` in backend
  output (Zephyr-style), chosen per-backend formatter (§9.2); today qorejs
  prints no level token at all, so casing is introduced by the `Log` plugin.
- The only non-renameable thing is `QtMsgType` itself, and it is never
  user-visible.

## 5. Dispatch plane — LogCore, backends, and where it lives

### 5.1 Home: the `Log` QML plugin

`LogCore` lives in a `Log` QML plugin (`qt_add_qml_module`, Core+Qml, zero
qore-core — same pattern as `Tui`/`Qore`), exposed as a QML singleton:

```
qorejs main()                        qoreml / qml host
  installs a plain stderr handler      import Log  → plugin loads →
  at startup (today's behavior),         singleton ctor installs the
  then `import Log` upgrades it          handler (if none of ours yet)
        │                                     │
        └──────────────┬──────────────────────┘
                       ▼
       Tui host code (whoever constructs the TuiTerminal):
         Log.addBackend(scrollbackBackend)      ← via engine singleton
         Log.setDefaultSink(...)                  lookup, NOT a C++ link
```

Registration goes through the engine, so `Tui → Log` is a QML-import-time
reach, not a link edge — `Tui` stays a self-contained plugin. Before anything
imports `Log`, the plain handler routes debug/info→stdout, warn/error→stderr
exactly as `main.cpp` does today: non-logging scripts see zero change.

### 5.2 Backend interface (IMPLEMENTED)

```cpp
class LogBackend : public QObject {
    Q_OBJECT
public:
    virtual void emitRecord(const LogRecord& r) = 0;   // already accepts()-passed
    Q_INVOKABLE void setFilter(const QString& category, const QString& minLevel);
    Q_INVOKABLE void setDefaultLevel(const QString& minLevel);
    bool accepts(const LogRecord& r) const;            // LogCore calls before emitRecord
};
```

The implicit stderr sink is the **chained host handler** (qorejs's
`scriptMessageHandler` / qoreml's), unchanged — it is `StderrBackend` in
spirit, but kept as the chain so routing stays host-owned and byte-identical
(no re-deriving qorejs's debug/info→stdout split inside `Log`). `LogBackend`
is therefore only for **additional** sinks. `Log.addBackend(fb)` (after
`Log.fileBackend(path)`) registers one; `LogCore::fanOut()` runs synchronously
in the handler, after the chain, calling each backend's `accepts()` (its own
per-category/default minimum, severity-ranked — `QtMsgType` ints are NOT in
severity order, `QtInfoMsg == 4`) before `emitRecord`.

Built-in (in `Log`): `FileBackend` (append-mode, one decorated line per record
— `[HH:mm:ss.zzz] [INF] [net] msg @ file:line` — flush-per-record for crash
durability, mutex-guarded writes since the handler runs on the emitting
thread). The ring buffer itself backs `history()`. TUI-side: a scrollback
backend (writes via the InlineRegion `log()` path) registered by the host, and
`LogView` — a dumb widget **bound to the singleton's ring-buffer model**
(level-colored, module-filterable `ScrollView`), not itself a backend.

**Synchronous fan-out is a deliberate slice-3 simplification.** It makes
`FileBackend` correct with zero event-loop/exit-drain machinery (writes land
at the call site; per-record flush + the static-dtor close cover the no-loop
exit paths). The deferred main-thread flush (§2.2/§6.5) returns only when a
backend that can't be touched mid-frame exists — `LogView` (terminal writes
during `paint()`/bindings) and a network sink. Until then `FileBackend` is the
motive and it needs neither.

**Per-backend filter = a second gate, independent of the source.** A record
the source category gate let through (and the chain wrote to stderr) can still
be suppressed by a backend (`fb.setFilter("net","wrn")` drops `net` infos from
the file while they still hit stderr). A key may be exact OR a glob
(`fb.setFilter("js.*","err")`, `fb.setFilter("*","wrn")`): `*` matches any run
incl. dots (Qt `QT_LOGGING_RULES` intuition — spike §8 #3), exact keys always
beat globs, and among globs the most specific (longest literal) wins, equal
specificity → last set wins (the SOURCE side has its own wildcards via
`setFilterRules`).

### 5.3 Ring buffer — history *and* pending queue, with a flush cursor

One structure, three jobs (backs `LogView`, on-exit dumps, and the deferred
dispatch) — but two lifetimes: a record is *pending* until flushed to
backends, then remains *history* until overwritten. So the buffer carries an
explicit flush cursor; flushing advances the cursor, never evicts.

## 6. Constraints (V4 reality)

1. **JS args evaluate eagerly; support a lazy form.** Unlike C++ streams,
   `log.dbg('x', expensive())` evaluates `expensive()` before the gate. The
   gate still skips formatting + I/O. To also skip arg evaluation: if the
   first arg is callable (`QJSValue::isCallable()`), gate first
   (`cat.isDebugEnabled()`), invoke the thunk only on pass; its return is the
   message (string or args-array). One method, type-sniffed — no separate
   `DBGL`. Only precludes logging a function *value* as leading arg
   (a non-case).
2. **Varargs don't exist for `Q_INVOKABLE`.** `LOG.INF(msg, a, b)` needs
   either trailing `QJSValue` default parameters (moc expands defaults into an
   overload set → quirk #11 territory: add a dispatch test per arity) or a
   single message + array signature. Pin this during the spike (§8).
3. **Reentrancy during render** — solved structurally by the handler
   enqueue + main-thread flush (§2.2).
4. **Cross-thread logging.** Qt calls the handler on the *emitting* thread
   (Workers each run their own engine/thread), so the handler body is a
   mutex enqueue; flush stays on the main thread (terminal/`LogView` backends
   are main-thread-only). Unlike `EventTracker` (quirk #22) nothing is
   per-thread here — the handler slot is genuinely process-global.
5. **Exit paths must drain.** The 0-timer flush never fires on the hard-exit
   sentinel path (`QCommandLineParser.process()` returns without entering the
   loop) and races the uncaught-exception exit-1 path. Drain synchronously on
   `aboutToQuit` and in `reportIfError`; Critical records are already on
   stderr via immediate mode, so crash paths lose at most sub-error records.
6. **Quirk #21** applies if qorejs aliases level enums onto a bare JS global
   (`copyEnumsToJsValue`).

## 7. Mode-aware default backends (dependency inversion)

Unchanged in spirit from the first draft: the dispatcher does NOT detect the
terminal. Whoever constructs the `TuiTerminal`
(see `plans/011-tui-terminal-abstraction.md`) registers/selects backends on the
`Log` singleton:

- **InlineRegion** (non-alt-screen): real scrollback exists → scrollback
  backend.
- **Fullscreen** (alt-screen): raw writes corrupt the frame → `LogView`,
  file, or ring buffer drained on exit.
- **`--serve` / headless**: stderr or file.
- **`--remote-ui`**: selects the network backend over the session channel (implementation in `plans/009-tui-remote.md` §6.4). The `--serve-state`/`--remote-state` (state seam) equivalent is done — `Log.callbackBackend` out, `Log.inject` in.

> **The network backend is a standalone sink, not a remote-ui feature.** Like
> Zephyr's `CONFIG_LOG_BACKEND_NET` (UDP to a collector, a peer of the UART/RTT/
> fs backends) or `FileBackend` opening a file, a `NetworkBackend` serializes a
> record and pushes it over a `QUdpSocket`/`QTcpSocket` (`Qore.Network`) to a
> configured host:port — usable on a headless box with no TUI at all (dev-laptop
> `netcat`, a syslog collector, a log aggregator). It depends on `Qore.Network`
> sockets only and is no longer blocked; `--remote-ui` is merely one *mode that
> selects it*. The mode LANDED for both seams (state 2026-07-26, screen
> 2026-07-28 — see `009-tui-remote.md` §6.4); the backend and the mode both ship.

### 7.1 `NetworkBackend` design — three orthogonal axes

`NetworkBackend` is a SINK (a `LogBackend`, `deferred() == true` — a socket is
main-thread-only, so it drains via the §2.2/§6.5 main-thread flush, never inline
on the emitting thread). It is NOT a source: no record ever flows *in*. Its
shape is three independent axes.

**Axis 1 — transport role.**
- `connect` (client): `QTcpSocket.connectToHost(host, port)` (or
  `QUdpSocket.writeDatagram` to host:port). Device dials OUT to a collector
  (`netcat`, `rsyslog`, an aggregator). Reconnect-on-drop is the backend's job.
- `listen` (server): `QTcpServer.listen(port)`. Device IS the server; a
  dev-laptop `nc device 9000` dials in to tail. `emitRecord` **broadcasts** the
  serialized record to every connected client; hold `QList<QTcpSocket*>`, drop
  on `disconnected`. Records emitted while no client is connected are DROPPED
  (the ring buffer already holds history; a late client sees records from
  connect-time forward — Zephyr net-backend semantics). Bytes a client SENDS
  are control only (Axis 3), never log data. UDP has no clean `listen` analog →
  `listen` is TCP-only.

Both roles push the SAME record traffic in the SAME direction (out). Only the
connection setup differs.

**Axis 2 — wire format** (per-backend formatter, §9.2):
- `line` — the `FileBackend` decorated line (`[HH:mm:ss.zzz] [INF] [net] msg @
  file:line`), `\n`-terminated. Human/`tail`-friendly. Default. Lossy (not
  machine-decodable) — fine because nothing decodes it (no source).
- `json` — JSONL, one object per line: `{"ts":…,"level":"INF","cat":"net",
  "msg":…,"loc":"file:line","thread":…}`. For aggregators (Loki/ELK).
- `syslog` — RFC 5424 (`<PRI>1 timestamp host app procid msgid sd msg`), PRI =
  facility·8 + severity. Implemented (2026-07-17) as a `syslog` branch in
  `NetworkBackend::serialize`:
  - **facility** — configurable `facility` property (string token
    kern/user/.../local0-7), default `local0`=16; unknown → warn + local0.
  - **severity** — a DIRECT `QtMsgType`→RFC-5424 table, NOT `logSeverityRank`
    inverse (the rank 0..4 doesn't map onto syslog 0..7): Debug→7, Info→6,
    Warning→4, Critical→3 (Error — qorejs `err()` is Critical and `levelToken`
    renders it "ERR"), Fatal→0. `QtCriticalMsg`=Error(3), not Critical(2).
  - **host/app/procid derived** (lean API — no tag-override props):
    `QSysInfo::machineHostName()` (→"localhost" if empty) / argv[0] basename
    (→"qorejs") / `applicationPid()`. MSGID fixed `-`.
  - **category** rides in STRUCTURED-DATA `[meta category="<esc>"]` (→`-` when
    empty); SD-PARAM VALUE escapes `"` `\` `]` (an unescaped `]` closes the
    SD-ELEMENT and corrupts TCP framing).
  - **timestamp** UTC, `yyyy-MM-ddTHH:mm:ss.zzzZ` (the `line` path's local time
    is for humans; a collector wants UTC).
  - **MSG** CR/LF collapsed to space unconditionally (transport-agnostic; an
    embedded LF would break TCP newline framing). `json` is unaffected
    (`QJsonDocument` escapes `\n`). The `line` format has the same latent issue
    and is deliberately unchanged here.
  - UDP framing = one datagram per record (connected-UDP `write`); TCP =
  newline-delimited (RFC 6587 non-transparent). Octet-counting deferred.
  Regression: `tests/test-lognet-syslog.js` (TCP) + `tests/test-lognet-syslog-udp.js`.

**Axis 3 — filtering (the reusable `LogFilter`, see §7.2).** Two independent
gates before a record reaches a socket:
- **Static per-backend filter** (both roles): the existing `setFilter` /
  `setDefaultLevel` surface, unchanged.
- **Per-connection dynamic filter** (`listen` role only): each accepted client
  MAY narrow what it receives by sending a newline-framed control line:
  `{"level":"inf","cat":["net.*","js.*"]}` (JSON, one verb — set-filter). No
  control line → pass-through (a dumb `nc` gets everything the static filter
  let through). This is why the client's inbound bytes need parsing, but the
  grammar is a bounded FILTER SPEC, not a record decoder — the client can
  narrow its subscription, never inject a record (no ingress path, no loop
  hazard). `emitRecord` broadcast is then two-stage per client:
  `backend.staticFilter.accepts(r)` (already gated by LogCore) **then**
  `clientFilter.accepts(r)` before writing to that socket. Per-connection
  filters live main-thread-only (set on the control-line slot, read on the
  deferred flush) → lock-free.

### 7.2 `LogFilter` — extract the matcher into a reusable value type

The category→min-level matcher currently lives inline in `LogBackend`
(`m_filters` exact hash + `m_globs` glob vector + `m_defaultRank`, with
`setFilter`/`setDefaultLevel`/`accepts` and the `compileCategoryGlob`/
`globSpecificity`/`parseLevelRank` helpers). Lift it into a standalone
**`LogFilter`** — a plain copyable value (NOT a `QObject`, NO internal lock;
the OWNER provides locking). Then one matcher, three owners:
- static per-backend filter (today) — `LogBackend` holds one `LogFilter` behind
  its existing `m_filterLock`, delegating `setFilter`/`accepts`. API and the
  §5.2 semantics (exact beats glob, longest-literal glob wins, last-set breaks
  ties) unchanged — `tests/test-log.sh` §8 is the green safety net.
- per-connection filter (`NetworkBackend` listen role) — one `LogFilter` per
  client, main-thread-only, lock-free.
- any future client-facing backend reuses the same object.

This extraction is step 1 (pure refactor, no behavior change); the network
backend builds on top.

### 7.3 Build order (each ships standalone)

1. ✅ **`LogFilter` extraction** — DONE. Matcher lifted to `lib/log/log-filter.{h,cpp}`
   (plain copyable value, no lock; `LogBackend` holds one behind `m_filterLock`
   and delegates). Pure refactor, `test-log.sh` green.
2. ✅ **`NetworkBackend` connect-role**, `line` + `json` format, static filter —
   DONE. New `Qore.LogNet` plugin (`lib/qt-bindings/lognet/`): subclasses
   `LogBackend` across the `.so` boundary (links `log-module` + `Qt6::Network`,
   `$ORIGIN/../../Log` rpath), `deferred() == true`, lazy `connectToHost` +
   `write` (Qt buffers pre-handshake writes), TCP + UDP. Two doors:
   `import Qore.LogNet` (element) and `require('qore:lognet')`. Verified against
   `nc` (TCP + UDP) and in-process (`tests/test-lognet.js`). NOT in `lib/log`
   (keeps that plugin pure Core+Qml).
5. ✅ **`syslog` RFC 5424 format** — DONE (2026-07-17). Third `serialize()`
   branch; `facility` string property (default local0); direct severity table
   (Critical→Error=3); host/app/procid derived; category in STRUCTURED-DATA
   (`[meta category="…"]`, `]"`/`\` escaped); UTC timestamp; CR/LF sanitized in
   MSG. Verified in-process (`tests/test-lognet-syslog.js` — full severity
   table, case-insensitive + unknown facility, SD `]`-escape, CR/LF sanitize,
   filter) and over UDP (`tests/test-lognet-syslog-udp.js` — one datagram per
   record), + eyeballed against the TCP collector
   (`examples/log-syslog-forward.js`).
3. ✅ **listen-role** + broadcast — DONE. `mode` property ("connect"/"listen");
   listen binds a `QTcpServer` (TCP only — udp+listen warns), accepts clients
   into a `QList<QTcpSocket*>`, `emitRecord` broadcasts to all (no client →
   dropped), drops on `disconnected`. `Q_INVOKABLE start()` binds eagerly so a
   client can connect before the first record. Verified with two `nc` clients
   (late-join sees post-connect records only) + `tests/test-lognet-listen.js`.
4. ✅ **per-connection control protocol** + dynamic `LogFilter` — DONE. Each
   listen-mode client owns a `ClientConn` (socket + read buffer + `LogFilter` +
   `hasFilter`). A newline-framed JSON control line
   (`{"default":"off","filters":{"net":"inf","sys.*":"wrn"}}`) drives that
   connection's filter (`default`→`setDefaultLevel`, `filters` entries→
   `setFilter`), REPLACING it each time; malformed/non-object lines ignored (a
   client narrows its subscription, never injects). Broadcast is two-stage:
   static per-backend filter (LogCore) THEN the per-connection `LogFilter`. No
   control line → pass-through. `LogFilter` gained an `"off"`/`"none"` level
   (rank 100) so a drop-all default + explicit categories expresses a whitelist.
   Verified: `tests/test-lognet-filter.js` (client subscribes to only `net`;
   `sys` records dropped for it).

## 8. Spike before committing (verify-first, per project practice)

- **Bare attached call `LOG.INF(...)` in imperative JS on V4.** ❌ **DONE —
  disproven (2026-07-02, Qt 6.8.2).** V4's attached-type wrapper forwards only
  value/`QObject*` Q_PROPERTY reads to the attached object, not methods/slots/
  `QJSValue` props: `LOG.module` works, `LOG.INF` is `undefined`. Attached
  *property* survives; attached *method call* does not. See §3.2 and quirk #34.
- **QML front-end mechanism under V4/6.8.x.** ✅ **DONE — verified 2026-07-02,
  Qt 6.8.x, GCC 14.2 (local probe).** The load-bearing
  unknown is settled in favor of file-inference:
  1. **`QMessageLogContext.file` IS populated for every QML `console.*` call** —
     it carries the emitting `.qml` source URL (`file:///…/spike.qml`), with a
     correct `line` and `func="expression for onCompleted"`. Verified in both
     Debug and Release builds. → **file→category inference is viable.**
  2. **Killer detail: QML populates context *independent of
     `QT_MESSAGELOGCONTEXT`.** In a Release build *without* the flag, the C++
     `qCInfo` *control* showed `file="<null>" line=0` (macro-captured context,
     stripped in release), but **every QML console line still showed full
     `file`/`line`/`func`**. The QML engine fills `QMessageLogContext` from its
     own V4 frame tracking, bypassing the macro-gated path — so file-inference
     works under **stock qorejs/qoreml binaries (Release/RelWithDebInfo, no
     flag, no rebuild)**. (Quirk #35, recorded in CLAUDE.md.) C++ records don't
     need it: they carry
     the category name explicitly via `Q_LOGGING_CATEGORY`; the two planes
     complement (C++ = explicit category, QML = file-inferred or explicit).
  3. **`context.category`**: bare `console.log`/`console.info` → **`"qml"`**
     (the QML default category — resolves §9.3); category-qualified
     `console.info(cat,…)` → the `LoggingCategory`'s `name` (e.g. `"sensors"`).
  4. **`console.info(cat, msg, a, b, …)` works** — routes via the category, and
     **varargs survive and stringify** (`"… 42 true [1,2,3] [object Object]"`).
     This moots §6.2's varargs concern for the QML/console path (the concern was
     really about the now-dead `LOG.INF` method form); stock `console` handles
     varargs natively.
  5. **Category gate fires at the call site, pre-handler** —
     `console.debug(sensors,…)` with `defaultLogLevel: Info` never reached the
     handler. And **`QT_LOGGING_RULES` runtime gating works host-agnostically**:
     `sensors.info=false` dropped the Info lines (warn stayed);
     `sensors.debug=true` re-enabled the gated debug line.
  6. **Host cross-check**: identical routing/gate/varargs under qorejs **and**
     qoreml (both print only `msg`, confirming routing; context is present
     regardless per #2). (Side note: qoreml hangs on `Qt.exit()` issued from
     `Component.onCompleted` — pre-`exec` `QCoreApplication::exit` is a no-op,
     quirk #7; qorejs defers it, qoreml connects it directly. Pre-existing,
     unrelated to logging.)

  **Resolution of §9.6:** the QML front-end is **bare `console.info("msg")`**
  (module inferred in the dispatcher from `context.file`) as the default, with
  explicit `console.info(cat,…)` as the per-call override when one file needs
  >1 category. No `this`, no attached type, no method, **no per-file `cat`
  boilerplate** — the Spike-#1 ergonomic loss is fully recovered via a
  per-file (Zephyr-`LOG_MODULE`-faithful) mechanism. `Log.inf(this,…)` /
  base-item paths are demoted (unnecessary if file-inference covers QML).
  **§9.7:** `LOG.module:` becomes dead weight for QML (file-inference covers
  declaration too, via a file→category registry) — lean toward dropping it.
  **Still open (dispatcher-side, not V4):** how the file→category registry is
  populated (convention filename→category, or a one-line declaration in the
  file read at load) — pure `LogCore` design, no spike needed. Spike #3
  (runtime `QLoggingCategory` lifetime for the **JS-mode** `Log.get()` factory)
  remains, since JS mode has no `.qml` URL to infer from.
- **Runtime-constructed `QLoggingCategory` lifetime** (registry owns them;
  categories must outlive all call sites) and `setFilterRules` affecting
  runtime categories. ✅ **DONE — verified 2026-07-02, Qt 6.8.x, GCC 14.2
  (local runtime-category probe; 13/13 assertions pass).**
  The JS-mode `Log.get('net')` factory is viable:
  1. **`QLoggingCategory("name")` constructs at runtime**, registers in Qt's
     global category list, `categoryName()` is correct. The factory's registry
     owns them for **process lifetime** (never `delete` — a category referenced
     by Qt's global list or a pending emit is UAF if freed).
  2. **`qCInfo(*cat)` emits through Qt's normal path** — the handler saw
     `context.category = "js.net"`, so the dispatcher receives uniform records
     (same shape as C++/QML), and `context.category` is populated independent
     of `QT_MESSAGELOGCONTEXT` (quirk #35) → JS mode works under stock
     qorejs/qoreml with no rebuild.
  3. **`setFilterRules` affects runtime categories created *before* AND *after*
     the rule** (verified both directions) — they're re-evaluated, not frozen
     at construction. **Wildcard rules apply too** (`js.*.debug=false`).
  4. **Gating is real** — a `js.net.info=false` rule made `qCInfo` on that
     category silent (handler counter confirmed zero leak); warn still passed.
  5. **`setFilterRules` REPLACES the rule set, it is not additive** — a later
     single-rule call erased the earlier rules (categories reverted to
     defaults). **Design implication:** the dispatcher's `Log.setRules(...)`
     must merge/accumulate rules itself before calling `setFilterRules`; it
     cannot rely on Qt stacking them. (`QT_LOGGING_RULES` env / `qtlogging.ini`
     are merged by Qt separately and remain a read-only input.)
  The JS `.info(msg,…)`/`.dbg(thunk)` method shapes (§6.1/§6.2) remain a
  known V4-constrained impl detail (varargs via trailing `QJSValue` defaults,
  per quirk #11), not a spike-blocking unknown.

## 9. Open questions

| # | Question | Notes |
|---|----------|-------|
| 9.1 | Structured/key-value fields, or message+args only? | Zephyr is printf-style; JS could pass objects; `QMessageLogContext` carries no payload — would need encoding in msg or a side channel |
| 9.2 | Per-backend formatting, or format once? | Network backend may want raw records; `qFormatLogMessage` gives the pattern-formatted string cheaply per backend |
| 9.3 | Default module for JS mode with no `Log.get`? | Plain `console.log` lands in Qt's default category — **verified (spike #2): the QML default category is literally `"qml"`**; JS-mode default is Qt's `"default"`. Name them in backends accordingly |
| 9.4 | Category naming convention? | Dotted hierarchy (`tui.render`, `qore.net`) to exploit `QT_LOGGING_RULES` wildcards |
| 9.5 | Roadmap placement? | Independent of TUI remote; C++/stock-QML emission works today, so the `Log` plugin can land standalone whenever a consumer (LogView, scrollback backend) motivates it |
| 9.6 | QML call-form: `console.info(cat,…)` vs `Log.inf(this,…)` singleton vs base-item `TuiItem::inf` vs **file-inference** | **RESOLVED + IMPLEMENTED (slice 2)** → file-inference wins: bare `console.info("msg")`, module from `QMessageLogContext.file` (populated for QML independent of `QT_MESSAGELOGCONTEXT`); `console.info(cat,…)` is the per-call override. **Mechanism = basename (design A)**, memoized in `LogCore`. Relabel-only — see the load-bearing re-gate constraint in §3.2. |
| 9.7 | Keep the `LOG.module:` attached property at all? | **RESOLVED + IMPLEMENTED (slice 2)** → dropped for QML. Basename file-inference covers declaration via a file→category map; no reader needs `LOG.module:`. |

(Resolved from draft 1: module URI → standalone `Log` plugin (§5.1); attached
cascade walk → QObject parent (§3.2); compile-time filtering → Qt category
default levels; console integration → free, no redirect (§3.3).)

## 10. Key insights

1. **One leveled-module system in the process — Qt's.** `QLoggingCategory` IS
   the module table; C++/QML/JS front-ends all gate on it at the call site, so
   a `"net"` category is the same logical module everywhere, filtered once.
2. **Emission needs no linkage; dispatch needs no shared lib.** The emission
   plane lives in `libQt6Core.so` (which every `.so` already links), and the
   one-per-process message-handler slot is the dispatch rendezvous — this is
   what makes the design survive the repo's static-lib + dlopen-plugin layout
   (§2.1).
3. **TUI is a backend, reached via the engine.** Dependency arrow stays
   `Tui → Log`, but as a QML-singleton lookup, not a link edge; mode-aware
   sink selection is done by inversion (the host registers backends).
4. **`console.log` needs no redirect — it already arrives.** The console and
   the TUI scrollback become "just a module" and "just a backend" of the one
   stream; the InlineRegion special case retires.
5. **The ring buffer is the hub** — history, `LogView` model, on-exit dump,
   and pending queue in one structure, with an explicit flush cursor
   separating the pending and history lifetimes.
6. **The attached `LOG` is sugar, not a front-end.** It compiles down to a
   runtime category; everything below the gate is stock Qt. The V4 spike (§8)
   **did kill the `LOG.INF(...)` call form** — attached-type wrappers forward
   only property reads on V4 6.8, not methods — so the QML front-end falls back
   to stock `LoggingCategory` + `console.info(cat,…)`, losing the ergonomics
   but nothing in the model. The `LOG.module:` attached property (for
   module/cascade inference) still works and can stay.


## Status record (moved from CLAUDE.md, 2026-10-04)

Verbatim copy of the CLAUDE.md "Open topics" entry, moved here to keep
CLAUDE.md short. CLAUDE.md keeps a short summary + the rules that bind new code.

- **QML logging** — `plans/done/010-qml-logging.md`: the host-portable `Log` plugin
  (`lib/log/`, pure Core+Qml, like `qore-qml`/`Tui`) sits behind Qt's message-
  handler slot as the dispatch plane over `QLoggingCategory` (the emission
  plane). LANDED: dispatch spine + JS `Log.get("net").inf(...)` factory,
  file→category inference, `Log.history()` ring, `log.hexdump()`, `LogBackend` +
  `FileBackend` + per-backend filters + `timestampMs`, and slice 4 — the
  **deferred flush** (coalesced main-thread `flushDeferred` per loop turn drains
  `deferred()` backends + fires a `logged()` change signal; synchronous backends
  still fire inline in the handler; `aboutToQuit` drains on exit) plus
  **`LogView`** (`lib/log-view/`, a **pure-QML** plugin — `import LogView` —
  composing `Tui.ScrollView` bound to `Log.history()` via `Log.onLogged`, NOT a
  C++ Tui subclass, so no cross-plugin C++ linkage; level-colored, category/
  level-filterable, auto-tailing). Fullscreen apps call **`Log.muteChain(true)`**
  so the stderr chain doesn't corrupt the alt-screen (records still reach the
  ring/backends/LogView); making that swap automatic is the §7 terminal-
  abstraction work. Wildcard per-backend filters LANDED (`setFilter` takes a
  glob key like `js.*`/`*`; exact beats glob, most-specific glob wins).
  Network backend (a) LANDED as the dlopen'd **`Qore.LogNet`** plugin
  (`lib/qt-bindings/lognet/`, `import Qore.LogNet` / `require('qore:lognet')`) —
  a `NetworkBackend : LogBackend` (`deferred()`), three axes: transport ROLE
  (`connect` dials a collector / `listen` binds + broadcasts to `nc`-style
  tailers), wire FORMAT (`line`/`json`/`syslog` RFC 5424 — `facility` prop,
  direct severity table, derived host/app/procid, category in STRUCTURED-DATA),
  FILTER (static
  per-backend + per-connection dynamic — a listen client sends a newline-framed
  JSON control line `{"default":"off","filters":{...}}` driving its own
  `LogFilter`, two-stage broadcast). Links `log-module` cross-`.so` for the
  `LogBackend` base (`$ORIGIN/../../Log` rpath), NOT `qore-core` — passive sink,
  host-portable (loads under qoreml). The filter matcher was extracted to a
  reusable `LogFilter` value (`lib/log/log-filter.*`, gained an `off`/`none`
  level). Tests: `tests/test-lognet{,-listen,-filter,-syslog,-syslog-udp}.js`.
  Remaining:
  (b) streaming over the SCREEN-seam session channel LANDED (2026-07-28, same
  as the state seam): records ride the served Screen's WebSocket as a TEXT
  frame beside the tty binary stream, opt-in via `QOREJS_SERVE_LOG`, with
  per-session attribution (`Log.trackOrigins` + `LogBackend::setOriginFilter`).
  `Log.callbackBackend(fn)` ships, `Log.inject(rec)` receives (see the
  tui-remote entry).
