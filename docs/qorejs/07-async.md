# Async & the event loop

qorejs always runs a Qt event loop (`QCoreApplication::exec()`). Anything async
— timers, signals, promises, workers — interleaves with your top-level code, and
the script exits when the work is done. A few rules govern *when* "done" is, and
a handful of V4 quirks shape how you write async code.

## Auto-quit

A script exits cleanly when **both** are true:

1. the top level has finished, **and**
2. no async work is outstanding.

"Async work" is tracked by a refcount: every pending timer, signal-promise,
watcher, or worker increments it while pending and decrements when it settles.
When the top level finishes and the refcount hits zero, qorejs schedules a quit.

> **The quit is delayed ~5 ms, and that delay is load-bearing.** V4 interleaves
> Qt events with Promise microtasks, so a zero-delay quit fires *between* two
> `.then` steps and kills a promise chain mid-flight. Don't rely on a 0 ms gap.

The upshot: **your script stays alive as long as something is pending**, and
exits on its own once it isn't. Call `exit(code)` (or `Qt.exit(code)` in QML) to
exit explicitly before then.

## Signals

Connect a JS function to a Qt signal with `.connect()`:

```js
const p = new QProcess()
p.finished.connect(function () {
    print("exit code", p.exitCode())
    exit(0)
})
p.start("uname", ["-a"])
// (no waitForFinished — let the signal drive it)
```

### `signalToPromise(obj, signalName)`

Turns a one-shot signal into a Promise that resolves with the signal's arguments
as an array (see [Runtime globals](03-globals.md)).

## V4 quirks

These shape every async script. (V4 = the JS engine inside `QQmlEngine`.) For
the non-async ones too, see [Gotchas](13-gotchas.md).

- **No `async` / `await` syntax.** Use `.then()` chains. `Promise` itself works
  fine.
- **A JS signal handler receives ALL arguments** of a multi-arg Qt signal —
  `.connect(function(a, b, c) { … })` gets every arg. (`signalToPromise`
  resolves with all of them as an array.)
- **Uncaught exceptions inside `.then()` are silently swallowed.** The promise
  rejects but V4 never reports it. Always end a chain with an explicit
  `exit(0)` so you can tell it actually completed.
- **No `globalThis`.** Reach the engine global from JS via
  `(function(){return this})()`.

```js
// pattern: chain .then, end with exit(0) so a swallowed rejection is visible
signalToPromise(p, "finished").then(function () {
    print(p.readAllStandardOutput().toString())
    exit(0)
})
```

## Worker

`Worker` runs a script on a background **thread** with its own `QQmlEngine`
(constructed inside the thread), communicating by JSON-serialized messages.
Use it to offload CPU-bound or blocking work without freezing the loop.

```js
// main script
const w = new Worker("./worker-task.js")
w.onmessage = function (args) {
    print("result:", JSON.stringify(args[0]))   // the payload is args[0]
    w.terminate()
    exit(0)
}
w.postMessage({ file: "/big/data.csv" })
```

```js
// worker-task.js (runs on the worker thread)
onmessage = function (args) {
    const job = args[0]                          // unwrap the payload
    // …do the heavy work…
    postMessage({ rows: 12345 })
}
```

> **`onmessage` receives an *array*, not the payload.** The handler is called
> with a one-element array; read the message you sent as `args[0]`. (It mirrors
> Qt's signal-args convention.) `postMessage(x)` on the other side sends `x`,
> which arrives as `args[0]` here.

API (main-thread side): `new Worker(scriptPath)`, `w.postMessage(data)`,
`w.onmessage = fn`, `w.terminate()`.

- **Messages are JSON-serialized** across threads (`JSON.stringify` /
  `JSON.parse` in each engine). Only JSON types survive: **cycles throw
  `TypeError`** from `postMessage`, but **functions / `undefined` / `Symbol`
  values are silently dropped** (a `{fn: …}` field arrives as `{}`, no error),
  and `Date`/`Map`/`Set`/`QObject` stringify to `{}`/arrays. Don't assume a
  missing field is a worker bug.
- **A worker with an `onmessage` handler stays alive** (Web-Worker actor
  semantics) until you `terminate()` it; the idle auto-quit is suppressed so a
  later message can't hit a dead loop. A fire-and-forget worker (no handler)
  auto-quits when its work drains.

> **Always `terminate()` a handler-worker when you're done with it.** Because it
> holds itself alive, a worker you stop messaging but never terminate keeps the
> process from exiting — the main script never reaches its own clean auto-quit.
> Call `w.terminate()` (from either side of the last exchange) to release it. The
> `sqlite-worker.js` example sends a final `bye` and terminates; `worker-pool.js`
> terminates the whole pool once the last result lands.

## Error model

- **Argument errors** in wrappers throw `TypeError` (e.g. a non-callable passed
  to `setTimeout`).
- **Uncaught top-level exceptions** print a stack to stderr and exit 1.
- **`exit()` is deferred and sticky** — see [Runtime globals](03-globals.md).
  For an *immediate* terminal exit (e.g. after `--help`),
  `QCommandLineParser.process()` throws a hard-exit sentinel — see
  [CLI arguments](09-cli-args.md).

## Notes

- The async refcount is **per thread**. To run several engines on one thread
  (e.g. an embedded REPL beside a host engine), share one tracker across them —
  see [Embedding](11-embedding.md#shared-tracker).
- See also: `examples/countdown.js`, `examples/worker-demo.js`,
  `examples/worker-pool.js`, `examples/sqlite-worker.js`, `examples/watch-dir.js`.
