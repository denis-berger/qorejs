# Hard exit — synchronous script abort with a clean exit code

> **Status: DONE** (Approach A, v1 internal-only). `QCommandLineParser::process()`
> /`showHelp()`/`showVersion()` throw a hard-exit sentinel (`lib/qore-core/hard-exit.h`)
> recognized by `reportIfError` (`lib/qore-core/runner.cpp`), so they're terminal in
> JS mode — the script body no longer leaks, and `main()` returns the carried code
> without entering the event loop. `exit()` itself stays deferred. The notes below
> capture the gap exposed

## Context — why this exists

qorejs has **no way to abort a running script synchronously.** `exit(code)` (and
`Qt.quit()`/`Qt.exit()`, all routed through `ExitHelper` in `lib/qore-core/exit.cpp`)
is a *request*, not a halt: it queues `QCoreApplication::exit` via
`QTimer::singleShot(0, …)`. That deferral is forced by **quirk #7** —
`QCoreApplication::exit()` is a no-op before `app.exec()` runs, and scripts call
`exit()` during `engine.evaluate`, i.e. before `exec`. So the exit lands only
once the loop spins up.

Consequence, observable today: **code after `exit()` still runs.**

```
$ qorejs -e 'console.log("a"); exit(0); console.log("b");'
a
b                # ← runs, because exit() is deferred
```

`QCommandLineParser.process(argv)` inherits this exactly (it routes through the
same sticky `exit()` so the help/error code can't be clobbered). So a CLI tool:

```js
var p = new QCommandLineParser();
p.addHelpOption();
p.process(argv);          // on --help: prints help, requests exit(0) …
doRealWork();             // … then THIS runs too, before the loop exits
```

`tool --help` prints the help text **and then runs `doRealWork()`**. Exit code
and help output are correct; the leak is the subsequent script body. This is the
one rough edge of the auto-help feature that landed in
`lib/qt-bindings/js-command-line-parser.cpp`.

**Goal:** a way to abort the current `engine.evaluate` immediately with a given
exit code and no "Uncaught …" noise — so `process()` (and any future auto-exit
convenience) is genuinely terminal in the common JS-mode CLI case.

## Non-goal — QML mode

QML mode is **out of scope** for hard-exit. `runQmlFile`
(`lib/qore-core/qml-runner.cpp`) only inspects `component.isError()` (compile /
`create()` failures); a runtime exception thrown inside `Component.onCompleted`
is swallowed by the QML engine as a warning and never reaches `reportIfError`.
So a throw-based abort (the mechanism below) can't surface in QML mode without a
different seam (e.g. an `QQmlEngine::abort`/`quit` signal path). That's fine: QML
scripts do work in handlers/bindings, not a linear "process-then-work" flow, so
the deferred leak barely bites there. JS-mode CLI scripts are the 90% this
serves. (If QML hard-exit is ever wanted, it's a separate, larger item.)

## Approaches

### A. Sentinel exception + `reportIfError` recognition (recommended)

The exit path throws a tagged JS error carrying the intended code, and the
evaluate boundary recognizes it. Concretely:

- `ExitHelper::exit(code, /*hard=*/true)` sets the sticky code, then calls
  `engine.throwError(...)` with a sentinel — e.g. a property
  `result.property("__qoreHardExit").toInteger() == code` — so the throw unwinds
  the rest of the current `evaluate`.
- `reportIfError` (`lib/qore-core/runner.cpp`) gains one check at the top:
  if the error value carries the sentinel, **return the carried code and print
  nothing** (no "Uncaught …/stack"), skipping `app.exec()`. Every other
  exception path is unchanged.
- `QCommandLineParser::process()` calls the hard variant, so `--help`/`--version`
  /parse-error abort the script body immediately.

Opt-in via a flag / new entry point so **existing `exit()` semantics are
untouched** (`exit(0); f()` keeps running `f` — some timer/signal/REPL code
relies on exit being a non-local request, not an abort).

API shape (open — pick one):
- `exit(code, true)` — positional hard flag. Cheap, but easy to mis-type.
- `exit.hard(code)` — namespaced, unambiguous. Slight V4 quirk-#15 risk
  (attaching a method to the bound `exit` function works — `register-all.cpp`
  already does this for `QCryptographicHash.hash`).
- Keep `exit()` deferred; expose the hard path only internally to `process()`
  (no new JS surface) — the leanest. Probably the right v1: hard-exit is a
  convenience-mechanism, not a user-facing verb yet.

### B. Make `exit()` hard by default

Throw from every `exit()`. Rejected: it changes `exit()`'s contract broadly
(`exit(0); cleanup()` would skip `cleanup()`), risks timer/signal/REPL callers
that expect a request, and is a behavioral landmine. Only worth revisiting as a
deliberate major-version change with the test suite audited.

### C. `process()` returns a bool; scripts guard — LANDED (partial)

`process()` now returns `true` when it scheduled an exit (help/version/error),
`false` on a clean parse. The idiom `if (p.process(argv)) return;` **inside a
`main()`** stops the script body cleanly — `return` synchronously exits the
function and there's no top-level code after the `main()` call. Both ported
examples (`examples/grep.js`, `examples/hash-file.js`) use exactly this.

What it does **not** fix: top-level scripts with no `main()` wrapper. There
`return` is a syntax error, so `if (p.process(argv)) { … }` can't prevent code
*after* the `if` from running (deferred exit doesn't preempt the rest of the
eval). So hard-exit (Approach A) is still wanted for true top-level terminality;
the bool return is the pragmatic idiom that makes the common `main()`-wrapped CLI
clean today.

## Recommendation

**Approach A, v1 = internal-only hard path consumed by `process()`** (no new JS
global). Ship terminal `--help`/`--version`/error for JS-mode CLI tools without
expanding the public exit surface. Promote to a user-facing `exit.hard(code)` (or
`exit(code, true)`) later if scripts ask for it.

## Critical files

- `lib/qore-core/exit.cpp` / `exit.h` — `ExitHelper::exit` gains a hard mode
  that, after the sticky bookkeeping, throws a sentinel error via the engine
  (needs the `QQmlEngine*` it already holds).
- `lib/qore-core/runner.cpp` — `reportIfError`: recognize the sentinel, return
  its code silently. ~5 lines.
- `lib/qt-bindings/js-command-line-parser.cpp` — `requestExit()` calls the hard
  path instead of the deferred `exit()` global (the JS global lookup via
  `qjsEngine` goes away).
- Tests: extend `tests/test-cli.sh` — `qorejs <fix> --help` prints help and
  **nothing else**, exit 0; `exit`-after-process no longer leaks a trailing line.

## Open questions

- Sentinel shape: a synthetic `Error` subclass vs. a plain property tag. The
  property tag (`__qoreHardExit`) is the least intrusive; verify V4 surfaces it
  on the error `QJSValue` at the `evaluate` boundary (quirk #33-adjacent —
  promise reactions are the known silent-drop case; a synchronous throw through
  `evaluate` should be fine, but verify).
- Does `engine.throwError` mid-`Q_INVOKABLE` unwind cleanly through nested
  `require()`/`.then()` frames, or only the top-level `evaluate`? (A throw from
  inside a `.then` is today silently swallowed — quirk #17 — so hard-exit must
  be a top-level-script path, not an async one. `process()` is synchronous, so
  fine; document the async limitation.)
