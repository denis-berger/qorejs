# Working with V4

V4 is the JavaScript engine inside `QQmlEngine`. It is not Node and not a browser
— it differs from both, and from the ECMAScript spec, in ways that shape every
binding. This page groups the differences that bite binding authors, by theme,
with the highest-impact ones illustrated.

> **The canonical list is `CLAUDE.md § V4 quirks worth knowing before adding
> bindings`** — ~36 numbered entries. Source comments and tests cite them as
> `quirk #N`, so that list stays authoritative and this page **does not renumber
> or copy it**; it's the readable map. The standing audit of which entries are
> stale/over-broad lives in [`plans/014-v4-quirks.md`](../../plans/014-v4-quirks.md)
> (verify a quirk's real scope before letting it constrain a design). For the
> *scripter*-facing subset, see [`docs/qorejs/13-gotchas.md`](../qorejs/13-gotchas.md).

## Type marshalling

The biggest category — how C++ types cross into JS.

- **Only `Q_INVOKABLE`/slots/`Q_PROPERTY` are callable** (#16). Plain public
  methods are invisible; re-expose them as `Q_INVOKABLE` forwarders. On a raw
  `QObject*` returned from a call, this is especially sharp — wrap it.
- **Inherited `Q_ENUM`s DO propagate** through `newQMetaObject()` (#1, refuted
  on 6.8.2) — a wrapper subclassing the enum-owning Qt class surfaces its
  `Q_ENUM`s unmirrored. Mirror only when there's no inheritance (the
  `QIODevice` enum-only stub; namespace enums like `tui::Key`). Inherited slots
  still aren't surfaced (#20) — re-expose those as `Q_INVOKABLE` forwarders.
- **Singletons via `newQObject()` don't surface enums** (#21) — patch them on with
  `copyEnumsToJsValue()` ([`register-util.h`](../../lib/qore-core/register-util.h)).
- **`QStringList` is not `Array.isArray`** (#10), but it carries the full
  `Array.prototype` API — `.length`, `.forEach`, `.map`, `.filter`, `.join`,
  `.indexOf` all work and `.map()`/`.filter()` return a real `Array`. Only reach
  for `slice.call`/`Array.from` when something strictly checks `Array.isArray`.
- **Wrapper objects can't be passed as typed C++ reference params** (#12). `const
  JsFoo&` won't convert — take `QObject*`, `QString`, or primitives.
- **`Q_GADGET` value types lose mutations** on the JS side — wrap value types as a
  `QObject` with a member instead ([Adding a binding, Style B](02-adding-a-binding.md#style-b--has-a-value-wrapper)).
- **`Q_PROPERTY` shadows a same-name `Q_INVOKABLE`** (#13) — pick one.
- **Overload resolution** (#11) is mostly fine on 6.8.2 for distinct arities/types,
  but V4 has no integer type: a `qint64`-vs-`double` pair at the same arity is
  **not** disambiguable — every JS number is a double, so the `double` overload
  always wins. Don't expose a qint64 number overload; route integer-valued doubles
  inside the one `double` method. And never name a wrapper method `toString` — V4
  resolves `Object.prototype.toString` over it (use `format`/`formatNumber`).

## Async & promises

- **No `async`/`await` syntax** (#2). Use `.then()` chains; `Promise` itself works.
- **A JS signal handler receives ALL args** of a multi-arg signal (#3, refuted
  on 6.8.2 for the `.connect(fn)` path). The old "only the first arg" was the
  deprecated QML implicit-injection form. `signalToPromise` resolves with the
  full arg list.
- **Uncaught exceptions inside `.then()` are silently swallowed** (#17). The
  promise rejects but V4 never reports it — end chains with an explicit `exit(0)`.
- **Microtask/quit timing** — V4 interleaves Qt events with Promise microtasks, so
  the auto-quit uses a **5 ms** (not 0 ms) singleShot (#5), and `signalToPromise`
  releases its tracker via `inner.then(release)`, not inside the handler (#4). To
  attach a `.then` from C++, route the promise through a temp global and `.then` it
  inside a fresh `evaluate` — a post-evaluate `.then` on a held `QJSValue`
  registers nothing that fires (#33).

## Lifecycle & exit

- **`exit()` is deferred and sticky** (#6, #7). `QCoreApplication::exit()` is a
  no-op before the loop runs, so `exit()` defers via `singleShot(0)`; the first
  call wins. Code after `exit()` still runs. For a synchronous terminal abort, use
  the [hard-exit sentinel](04-runtime-and-events.md#exit-two-kinds).
- **`throwError()` during `componentComplete()` blocks V4 dispatch** (#28) — a
  pending exception there stalls timer/signal dispatch. Use `qWarning()` for
  non-fatal Screen-init issues; `throwError()` only for genuine programmer errors.
- **Worker lifecycle** — construct the worker engine inside the thread lambda
  (#24), never chain `finished → deleteLater` in `terminate()` (#25), and retain
  the tracker for a handler-worker (#31). See
  [Runtime § Worker](04-runtime-and-events.md#worker).

## Globals & modules

- **No `globalThis`** (#32). Reach the engine global from JS via
  `(function(){return this})()`.
- **JS-side global mutation DOES reach the engine global** (#9, refuted on
  6.8.2). `(function(){return this})()` is `engine.globalObject()`; assignments
  via it, implicit `x=`, or top-level `var` persist across `evaluate` boundaries.
  From C++ use `engine.globalObject().setProperty(...)`.
- **`importModule()` is the only way to run ESM** (#23). `evaluate()` rejects
  `import`/`export` as syntax errors. A module that cannot be compiled comes back
  as a value (`ns.isError()`); what one throws while it runs is only in
  `engine.hasError()`/`catchError()`.
- **From C++ a thrown value looks like a returned one**: `QJSValue::call()` and
  `evaluate()` hand back either, so `isError()` misses `throw "text"` and takes a
  returned `Error` for a thrown one. Use `evaluateJs()`, `importJs()` and
  `JsCaller` ([`js-call.h`](../../lib/qore-core/js-call.h)), which tell.

## Message routing & logging

- **`console.log` goes to stderr by default in Qt** (#8) — `main.cpp` installs a
  handler routing debug/info to stdout, warn/error to stderr.
- **QML `console.*` fills `QMessageLogContext` even in Release** (#35) — C++ `qC*`
  does not (its context strips without `QT_MESSAGELOGCONTEXT`). This is why
  file→category inference works ([logging](../qorejs/14-logging.md)).
- **`QLoggingCategory(const char*)` does not copy the name** (#36) — it stores the
  pointer verbatim (assumes a string literal). A runtime category from a temporary
  dangles; own the UTF-8 for process lifetime.

## See also

- `CLAUDE.md § V4 quirks` — the canonical numbered list (cited as `quirk #N`).
- [`plans/014-v4-quirks.md`](../../plans/014-v4-quirks.md) — the staleness audit.
- [Adding a binding](02-adding-a-binding.md) · [Runtime & events](04-runtime-and-events.md).
