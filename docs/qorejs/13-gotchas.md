# Gotchas (V4 quirks)

qorejs runs on **V4**, the JavaScript engine inside `QQmlEngine`. It's a capable
ES engine, but a handful of behaviours differ from Node or a browser — mostly
because Qt's value marshalling and event loop sit underneath. This page collects
the ones a *scripter* hits (the [async page](07-async.md) covers the loop rules
in depth; this is the quick-reference for everything else). None are bugs in your
code — they're the shape of the platform.

## Language

- **No `async` / `await` syntax.** V4 (Qt 6.8) rejects it. `Promise` itself works
  — use `.then()` chains. [`signalToPromise`](03-globals.md) turns a one-shot
  signal into a promise you can `.then`.
- **No `globalThis`.** Reach the engine global object from JS with
  `(function(){return this})()` — the same object `exit`, `argv`, etc. live on.
  Plain assignments (`foo = 1`), top-level `var`, and setting on that global
  object all persist across the script (and across `evaluate` boundaries, e.g.
  into a later `setTimeout`/REPL line). The old "`globalThis.X` doesn't stick"
  note was just this same gap — `globalThis` doesn't exist, so that literal
  form throws `ReferenceError`.

## Async & promises

- **A JS signal handler receives ALL arguments** of a multi-argument Qt signal
  (the `(a, b, c) => …` form works). The old "only the first arg" applied to
  the *deprecated QML implicit-injection* form (`onSig: f(a, b)` with no formal
  params), not to `.connect(fn)`. `signalToPromise(sig)` resolves with **all**
  the args as an array, for any arity.
- **Uncaught exceptions inside `.then()` are silently swallowed.** The promise
  rejects but V4 never prints it. End a chain with an explicit `exit(0)` so you
  can tell it actually ran to completion.
- **The script auto-quits ~5 ms after the loop goes idle.** Don't rely on a
  zero-delay gap between `.then` steps — see [Async § auto-quit](07-async.md#auto-quit).
- **`exit()` is deferred and sticky.** Code after `exit()` in the same block
  still runs; the first `exit(code)` wins. For an *immediate* stop use
  [`QCommandLineParser.process()`](09-cli-args.md). See
  [Runtime globals](03-globals.md#exitcode--0).

## Values & types

- **`QStringList` isn't `Array.isArray`, but it has the full `Array` API.**
  Methods returning `QStringList` (`QDir.entryList`, `Fs.walk`, a
  `SelectionList.selectedItems`, …) give an array-like whose
  `Array.isArray()` is `false`, yet `.length`, `.forEach`, `.map`, `.filter`,
  `.join`, `.indexOf` all work and `.map()`/`.filter()` return a real `Array`.
  Iterate/transform directly; only `Array.prototype.slice.call(list)` (or
  `Array.from`) if something strictly checks `Array.isArray`. See
  [Binary data](10-binary-data.md#the-qstringlist-caveat).
- **`QByteArray` ↔ `ArrayBuffer`.** Byte-returning APIs give an `ArrayBuffer`;
  `.toString()` decodes it as **UTF-8**. Writing accepts an `ArrayBuffer` back.
  See [Binary data](10-binary-data.md).
- **`QFile.atEnd()` is `true` immediately on `/proc` files.** Don't loop on
  `while (!f.atEnd())` — loop on `readLine()` and stop when it returns empty.

## Overloads & wrappers

- **Some overloaded methods are renamed.** `QDateTime.toString(fmt)` is exposed as
  **`format(fmt)`** (the bare/one-arg `toString` overload pair mis-dispatched in
  V4); plain `toString()` still returns ISO. If a wrapper renames something, the
  [Qt surface](05-qt-surface.md) page notes it.
- **Only `Q_INVOKABLE` / slot / `Q_PROPERTY` members are visible.** Regular C++
  methods on a raw `QObject*` (e.g. a `QNetworkReply`) aren't callable from JS
  unless the wrapper re-exposes them. That's why replies expose `readAll()` /
  `statusCode()` explicitly.
- **Enums are inherited, not always re-mirrored.** A wrapper that *subclasses*
  the enum-owning Qt class surfaces that class's `Q_ENUM`s directly
  (`QProcess.NotRunning`, `QProcess.NormalExit`, …) — inherited `Q_ENUM`s DO
  propagate through `newQMetaObject()`. A class mirrors its own copy only when
  it doesn't inherit the owner (the `QIODevice` enum-only stub, the `Key`/
  `Mod` namespace enums).

## Modes

- **ES `import` / `export` only run in `.mjs` mode** (or via `importModule`) —
  `engine.evaluate` (plain `.js`) rejects them as syntax errors. See
  [Modules § ES modules](04-modules.md#es-modules).
- **In QML mode use `Qt.exit()`, not `exit()`.** The `Qore` / `Tui` modules are
  host-agnostic and must also run under `qoreml`, which defines no JS globals.
- **`process()` is JS-mode-only.** QML swallows throws from `Component.onCompleted`,
  so the hard-exit sentinel can't unwind there — in QML use `parse()` + `isSet()`.

## Where these come from

This page is the scripter-facing digest. The full engineering record — with the
exact Qt version each was observed on and the workaround in the binding code —
lives in the project's `CLAUDE.md` ("V4 quirks worth knowing") and the standing
re-verification pass in `plans/014-v4-quirks.md`. If a quirk here ever seems too
broad, that's the place to check its precise scope.
