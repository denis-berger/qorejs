# QML logging framework — Zephyr-style logging over QLoggingCategory

> **Status: design exploration, revised.** Nothing implemented. First draft
> specified a from-scratch `LogCore` (own level enum, own module table, own
> C++ macro front-end). Review found that Qt's logging-category system
> already provides the emission half — and dissolves this repo's worst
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

The **attached `LOG` type** from the original sketch survives as optional
sugar in the `Log` QML module — same call-site ergonomics, now compiling down
to a category:

```qml
Item {
    LOG.module: "sensors"        // optional; cascades to children
    Component.onCompleted: {
        LOG.INF("started", a, b)   // module inferred = "sensors"
        LOG.hexdump("frame", buf)  // QByteArray / ArrayBuffer
    }
}
```

Each call: resolve module (own `module` → nearest parent attachment → `.qml`
filename from the source URL) → look up / create a runtime
`QLoggingCategory("sensors")` in a name→category registry
(`Q_LOGGING_CATEGORY` is only the compile-time convenience; the class
constructs fine dynamically) → gate → emit through the normal Qt path. Beneath
the sugar it is indistinguishable from `console.info(cat, …)`.

Cascade walk: **QObject parent**, settled — TuiItem's `data` default property
already QObject-parents both visual children and non-visual resources (V4
quirk #27), so the visual and QObject trees coincide for this purpose.

### 3.3 JS mode — a logger factory (new; the flagship mode needs a front-end)

qorejs's primary mode is `.js` scripts, where no attached type can exist (no
QML objects). The `Log` singleton exposes a factory:

```js
const log = Log.get('net');       // returns/creates the "net" category logger
log.info('connected to', host);
log.dbg(() => `state ${expensive()}`);   // lazy form, see §6.1
log.hexdump('frame', buf);
```

`console.log`/`warn`/`error` keep working and need **no redirect**: they
already arrive at the handler under the default category — "console is just a
module" falls out for free (this retires the TUI console-redirect problem;
the InlineRegion scrollback becomes just one backend).

## 4. Feature mapping (Zephyr → here)

| Zephyr | Here |
|---|---|
| `LOG_ERR/WRN/INF/DBG` | `qCCritical/qCWarning/qCInfo/qCDebug` (C++), `console.error/warn/info/debug(cat,…)` or `LOG.ERR/WRN/INF/DBG` (QML), `log.err/wrn/inf/dbg` (JS) |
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

### 5.2 Backend interface

```cpp
class LogBackend : public QObject {
    Q_OBJECT
public:
    virtual void emitRecord(const LogRecord& r) = 0;  // already level-passed
    void setFilter(const QString& module, QtMsgType min);
};
```

Built-in (in `Log`): `StderrBackend` (default, reproduces current routing),
`FileBackend`, the ring buffer itself. TUI-side: a scrollback backend (writes
via the InlineRegion `log()` path) registered by the host, and `LogView` — a
dumb widget **bound to the singleton's ring-buffer model** (level-colored,
module-filterable `ScrollView`), not itself a backend.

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
(see `plans/tui-terminal-abstraction.md`) registers/selects backends on the
`Log` singleton:

- **InlineRegion** (non-alt-screen): real scrollback exists → scrollback
  backend.
- **Fullscreen** (alt-screen): raw writes corrupt the frame → `LogView`,
  file, or ring buffer drained on exit.
- **`--serve` / headless**: stderr or file.
- **`--remote-ui`**: a network backend — logs stream to the client.

## 8. Spike before committing (verify-first, per project practice)

- **Bare attached call `LOG.INF(...)` in imperative JS on V4.**
  `QQmlTypeWrapper` resolving enums first, then the scope object's attachment,
  *should* make `LOG.INF(…)` and `LOG.module:` coexist — but this exact shape
  is untested on V4 (6.8).
- **`console.info(LoggingCategory, …)` under V4** in all three hosts
  (qorejs QML mode, `qoreml`, JS mode via a constructed category).
- **Runtime-constructed `QLoggingCategory` lifetime** (registry owns them;
  categories must outlive all call sites) and `setFilterRules` affecting
  runtime categories.
- **Varargs signature** (§6.2): defaults-overload-set dispatch test.

## 9. Open questions

| # | Question | Notes |
|---|----------|-------|
| 9.1 | Structured/key-value fields, or message+args only? | Zephyr is printf-style; JS could pass objects; `QMessageLogContext` carries no payload — would need encoding in msg or a side channel |
| 9.2 | Per-backend formatting, or format once? | Network backend may want raw records; `qFormatLogMessage` gives the pattern-formatted string cheaply per backend |
| 9.3 | Default module for JS mode with no `Log.get`? | Plain `console.log` lands in Qt's default category — name it "console" in backends? |
| 9.4 | Category naming convention? | Dotted hierarchy (`tui.render`, `qore.net`) to exploit `QT_LOGGING_RULES` wildcards |
| 9.5 | Roadmap placement? | Independent of TUI remote; C++/stock-QML emission works today, so the `Log` plugin can land standalone whenever a consumer (LogView, scrollback backend) motivates it |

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
   runtime category; everything below the gate is stock Qt. If the V4 spike
   (§8) kills it, the stock `LoggingCategory` + `console.info(cat,…)` path
   loses nothing but ergonomics.
