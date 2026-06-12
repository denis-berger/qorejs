# QML logging framework — Zephyr-style logging for QML/JS

> **Status: design exploration.** Nothing implemented. This captures the idea
> and the seams so future-us remembers the shape and why it is host-agnostic.

A structured logging facility for QML/JS — levels, per-module filtering,
pluggable backends — to replace ad-hoc `console.log`. Modeled on Zephyr's log
subsystem (`LOG_INF`/`LOG_WRN`/per-module levels/deferred backends), adapted to
QML idioms.

## 1. Design principle — C++ core, QML is one front-end, TUI is just a backend

**There is one logging system, not two. `LogCore` is C++ (`Qt Core` only — no
`Qml`, no TUI, no QtGui). QML is a thin front-end onto it; C++ macros are
another. Both feed the same module table, filters, ring buffer and backends.**

The dependency stack is `Core → LogCore → { C++ macros | Log QML module }`,
with `Tui` off to the side as a *backend provider*:

```
        LogCore  ── Qt Core only (no Qml) ──
        levels · module table · backends · ring buffer · dispatch · format
         ▲                                        ▲
   C++ front-end                            QML front-end (Qml dep lives HERE)
   LOG_MODULE("net") + LOG_INF(...)         LOG attached type (LOG.INF)
```

Putting `Qml` in the *front-end* (not the core) means the qorejs runtime, the
Qt bindings and the **C++ TUI widgets** can log with no engine present at all.
The QML front-end runs unchanged under any QML host: `qml`, `qmlscene`,
`qoreml`, qorejs.

TUI is **downstream**: it registers backends (scrollback sink, a `LogView`
widget) and can mark itself the active default sink. **The dependency arrow is
`Tui → Log`, never `Log → Tui`.** The core must never reference a terminal,
a Screen, or a cell buffer. Mode-aware backend selection (§7) is achieved by
*inversion*: whoever sets up the terminal registers/selects backends on the
core; the core stays ignorant of who is calling.

This mirrors the existing module layout: like `Tui`, `Log` is a self-contained
`qt_add_qml_module` plugin with zero qorejs-core dependency. Candidate URI:
standalone `Log` (or `Qore.Log`). TBD (§9).

## 2. Two pieces — a core + an attached front-end

Mirrors Zephyr's split of *log core + backends* vs *per-module `LOG_*` macros*.

### 2.1 `LogCore` — C++ singleton (the "core")

Qt `Core` only; thread-safe `record()` (logs arrive from Worker threads — §8).
Owns everything global and stateful:
- per-module level table (`{"sensors": Dbg, "net": Wrn}`), runtime-settable.
  **Flat namespace shared by C++ and QML** — a C++ `"net"` module and a QML
  `"net"` module are the same logical module; filter once, both quiet.
- registered **backends** (sinks) + their per-module filters
- formatting (timestamp, level tag, module, color)
- dispatch (queued — see §8)
- a **ring buffer** of recent records (queryable; backs `LogView` and
  on-exit dumps)

A `LogRecord` carries `{level, moduleId, timestampNs, threadId, msg, args,
origin}`. `origin` is optional: C++ fills `std::source_location` (`file:line`),
QML fills the `.qml` URL + `sourceItem`. Backends see C++ and QML records
**interleaved by timestamp**, indistinguishable.

### 2.3 `LOG_*` — C++ front-end (the "macros")

Zephyr-style, for C++ call sites (runtime + bindings + C++ TUI widgets):

```cpp
LOG_MODULE("net");                  // per-TU: static module handle + compile-time level
...
LOG_INF("connected to {}", host);   // gated, formatted only if enabled
LOG_DBG(...);                        // expands to nothing if TU level < DBG
```

The C++ front-end gets the two things V4 cannot (§8): **compile-time cutoff**
(`LOG_DBG` stripped below the TU's configured level → zero cost) and
**naturally-deferred formatting** (the macro guards before formatting). Same
runtime level table as QML, so `setModuleLevel()` affects both.

**Optional C ABI:** an `extern "C" qlog_record(moduleId, level, msg)` shim over
`LogCore` is trivial if a non-C++ TU or a Zephyr-identical C feel is ever
wanted. Default is the C++ macros; the C door stays open without bending the
design.

### 2.2 `LOG` — QML attached type (the "macros")

The call site. Registered as an **attached type** so that writing `LOG.INF(...)`
*inside an Item* resolves to a per-Item attachment object — it looks global but
is scoped to the enclosing item, which is exactly where module identity comes
from.

```qml
Item {
    LOG.module: "sensors"        // optional; cascades to children
    LOG.level:  LOG.Dbg          // optional per-subtree threshold override

    Component.onCompleted: {
        LOG.INF("started", a, b)   // module inferred = "sensors"
        LOG.WRN("low battery")
        LOG.hexdump("frame", buf)  // QByteArray / ArrayBuffer
    }
}
```

`LOG.INF`/`WRN`/`ERR`/`DBG` are `Q_INVOKABLE` on the attachment. Each call:
1. **resolves module**: own `module` → nearest parent `LOG` attachment with one
   set (`qmlAttachedPropertiesObject<LOG>(parent, false)` walk) → else default
   to the **`.qml` file name** (the engine knows the source URL). So "file =
   module" like Zephyr, but automatic — no `LOG_MODULE_REGISTER`.
2. **resolves effective level**: own `level` → inherited → core default, and
   **gates before formatting** — filtered calls return immediately.
3. forwards `{level, module, ts, msg, args, sourceItem}` to `LogCore`.

The cascade reuses the pattern already used for `Theme` role resolution and
`Tui.*` attached layout props — idiomatic here.

## 3. Levels

`OFF, ERR, WRN, INF, DBG` (Zephyr parity). Methods: `LOG.ERR/WRN/INF/DBG`,
plus a generic `LOG.log(level, ...)`. Uppercase chosen to match Zephyr muscle
memory and the original sketch.

## 4. Feature mapping (Zephyr → here)

| Zephyr | Here |
|---|---|
| `LOG_ERR/WRN/INF/DBG` | `LOG.ERR/WRN/INF/DBG` (+ `LOG.log(level, …)`) |
| `LOG_MODULE_REGISTER(name, lvl)` | `LOG.module`/`LOG.level` attached, or auto from `.qml` filename |
| `CONFIG_<MOD>_LOG_LEVEL` | `LogCore.setModuleLevel("net", LOG.Wrn)` (runtime) |
| backends (UART/RAM/net/fs) | pluggable sinks: stderr, ring buffer, file, TUI scrollback, `LogView` widget, network |
| per-backend per-module filter | `backend.setFilter(module, level)` |
| `LOG_HEXDUMP_*` | `LOG.hexdump(label, bytes)` |
| deferred logging thread | queued dispatch on a 0-timer (single event loop) — §8 |
| color levels | resolve via **Theme roles** (ERR→red, WRN→yellow, …) — only when a TUI backend renders; core stays color-agnostic |

## 5. Backend interface

A backend is a QObject the core hands records to. Pure-Qt backends ship in the
core module; TUI backends ship in `Tui`.

```cpp
class LogBackend : public QObject {
    Q_OBJECT
public:
    virtual void emitRecord(const LogRecord& r) = 0;  // already level-passed
    void setFilter(const QString& module, Level min);
};
```

Built-in (core, Core+Qml only): `StderrBackend`, `FileBackend`,
`RingBufferBackend` (the core's own queryable history).

TUI-provided (in `Tui`, depends on `Log`): a scrollback backend (writes via the
InlineRegion `log()` path) and a `LogView` widget bound to the ring buffer
(level-colored, module-filterable `ScrollView`).

## 6. console.log integration

`console.log`/`warn`/`error` stop being special-cased. A host (qorejs) can
redirect them into `LogCore` at module `"console"` with a level per method
(`log→INF`, `warn→WRN`, `error→ERR`). The Qt message handler
(`qInstallMessageHandler`) routes `qDebug`/`qWarning` the same way. This
**subsumes the TUI console-redirect problem**: the InlineRegion scrollback is
no longer a hardcoded `console.log` target — it is just one backend, and
`console` is just one module.

## 7. Mode-aware default backends (dependency inversion)

A backend cannot write wherever it likes — it depends on the active terminal,
which is the `TuiTerminal` abstraction (see `plans/tui-remote.md` rendering
seam / memory `project_tui_screen_io_layering`):

- **InlineRegion** (non-alt-screen): real scrollback exists → scrollback
  backend works.
- **Fullscreen** (alt-screen): no scrollback; raw writes corrupt the frame →
  logs must go to a `LogView` widget, a file, or the ring buffer drained on
  exit.
- **`--serve` / headless**: stderr or file.
- **`--remote-ui`**: a network backend — logs stream to the client (rejoins the
  remote roadmap).

**Inversion to keep `Log` host-agnostic:** the core does NOT detect the
terminal. Whoever constructs the `TuiTerminal` (qorejs/Tui host code) registers
the appropriate backend and calls `LogCore.setDefaultBackend(...)`. The core
exposes registration + default selection; it never imports Tui.

## 8. Constraints (V4 reality)

1. **No zero-cost compile-out; args evaluate eagerly.** Unlike Zephyr macros,
   `LOG.DBG("x", expensive())` always evaluates `expensive()` before the gate.
   The gate still skips formatting + I/O. To also skip arg evaluation, support a
   **lazy form**: `LOG.DBG(() => \`x ${expensive()}\`)` — the core invokes the
   thunk only if the level passes. Support both.
   **Detection: type-sniff.** If the first arg `typeof === "function"`, the call
   is lazy — gate first, then invoke the thunk (whose return value is the
   message) only on pass; otherwise eager. This keeps the call site clean (no
   separate `DBGL`/`lazy` method). The only thing it precludes is logging an
   actual function *value* as the leading argument — a non-case (stringify it if
   ever needed). Note the thunk may return either a finished string or an
   args-array, matching the eager signature.
2. **Reentrancy during render.** A `LOG` call inside `paint()`/a binding must
   not write to the terminal mid-frame. **Queue**: append to the ring buffer
   synchronously, flush to backends on a 0-timer. This also yields Zephyr's
   deferred-logging property for free.
3. **Cross-thread logging.** C++ logs arrive from Worker threads (each runs its
   own engine + thread). `LogCore::record()` is therefore a thread-safe enqueue
   (mutex or per-thread buffers); flush-to-backends stays on the main thread
   (terminal / `LogView` backends must write from there).

## 9. Open questions

| # | Question | Notes |
|---|----------|-------|
| 9.1 | Module URI: standalone `Log` or `Qore.Log`? | Standalone matches Tui's host-agnostic precedent |
| 9.2 | Default module when no `LOG.module` and no source URL? | Fallback string ("app"? "default"?) |
| 9.3 | Compile-time-ish filtering of whole modules? | Pure runtime only, or a startup config to drop modules before gate? |
| 9.4 | Structured/key-value fields, or message+args only? | Zephyr is printf-style; QML could pass JS objects |
| 9.5 | Per-backend formatting, or core formats once? | Network backend may want raw records, not formatted strings |
| 9.6 | Does the attached `LOG` cascade walk the visual tree or QObject parent? | Visual (TuiItem children) vs QObject parent differ for non-visual elements |
| 9.7 | Roadmap placement? | Independent of TUI remote; could land earlier as a standalone module |

## 10. Key insights

1. **The attached type makes `LOG.INF(...)` look global but scope per-item.**
   No `LOG_MODULE_REGISTER`, no passing `this` — the attachment carries module
   identity, defaulting to the `.qml` filename.
2. **One core, two front-ends.** `LogCore` is C++ (`Qt Core` only); QML `LOG`
   and C++ `LOG_*` macros are thin call-site layers over it, sharing one module
   table / filters / ring buffer / backends. Not two parallel systems — C++ and
   QML records interleave in one stream. `Qml` lives in the QML front-end, so
   engineless C++ (runtime, bindings, C++ widgets) can log too.
3. **TUI is a backend.** Dependency arrow `Tui → Log`. The core never references
   a terminal. Mode-aware sink selection is done by inversion (the host
   registers backends), not by the core detecting TUI.
4. **This subsumes the console-redirect problem.** `console.log` and the TUI
   scrollback both become "just a module" and "just a backend" of one system.
5. **The ring buffer is the hub.** It backs `LogView`, on-exit dumps, and the
   queued/deferred dispatch — one structure, three jobs.
