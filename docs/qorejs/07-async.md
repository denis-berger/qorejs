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
`w.onmessage = fn`, `w.onerror = fn`, `w.terminate()`.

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
- **`terminate()` stops JavaScript at once**, also an endless loop. A blocking
  native call (`p.waitForFinished(-1)`, a long query) runs to its end; if one is
  still running when the script exits, the process waits for it for 2 s.
- **Uncaught errors go to `w.onerror`**, as does a script that cannot be opened:
  `args[0]` is `{ message, stack }`. Without a handler they are printed to stderr with the
  worker's script name. The worker and the main script carry on either way. An error in a
  timer or a signal handler of the worker is only printed.
- **`exit(code)` in a worker ends the whole process**, not only the worker.
- **A worker has the globals of a main script**, except `onSignal`, `addImportPath`,
  `importPaths`, `Session` and `repl`. Its `Log` is the same log, but `Log.addBackend()` and
  `Log.callbackBackend()` throw a `TypeError` there: set backends up in the main script.
- **Children you start and do not wait for** (`QProcess`) keep running after the
  script exits. Those of a worker you `terminate()` are killed.

> **Always `terminate()` a handler-worker when you're done with it.** Because it
> holds itself alive, a worker you stop messaging but never terminate keeps the
> process from exiting — the main script never reaches its own clean auto-quit.
> Call `w.terminate()` (from either side of the last exchange) to release it. The
> `sqlite-worker.js` example sends a final `bye` and terminates; `worker-pool.js`
> terminates the whole pool once the last result lands.

## Session

`Session` is `Worker`'s **same-thread** sibling: an isolated `QQmlEngine` on the
*same* thread and the *same* event tracker, so one server process can hold one
independent JS/QML world per connection — separate globals, separate `require`
cache, separate singletons.

```js
const s = new Session()
if (!s.valid) { print(s.errorString); return }    // live-session cap reached

s.load("/opt/app/ui.qml", { ttyDevice: sock })    // initial properties
s.on("done", function () { s.destroy() })         // signals cross via on()

s.evaluate("var x = 1")                           // isolated: the host has no x
const r = s.evaluateLogged("1 + 1")               // { result: "2", log: "" }
s.get("title"); s.set("title", "x"); s.invoke("refresh", [1, 2])
s.destroy()
```

| | `Worker` | `Session` |
|---|---|---|
| Isolation | thread + engine | engine only |
| Calls | async, JSON messages | synchronous, direct |
| Blocking work | safe (own thread) | **stalls every session** |

API: `new Session()`, `.valid`, `.errorString`, `.loaded`,
`.compile(url)`, `.load(url, props)`, `.evaluate(src)`, `.evaluateLogged(src)`,
`.isComplete(src)`, `.complete(text, cursor)`, `.signature(text, cursor)`,
`.get(prop)`, `.set(prop, value)`, `.invoke(method, args)`,
`.setGlobal(name, value)`, `.addImportPath(dir)`, `.rootHas(url, property)`, `.rootDir`,
`.on(signal, callback)`, `.destroy()`, and the signal `quitRequested(code)`.

- **Hold a reference to every live session.** A `Session` is garbage-collected
  like any JS object; drop the last reference and it tears down at an
  unpredictable time. Servers keep an array (see `--serve`).
- **A session cannot end the host.** `exit` is not installed in a session
  engine, and POSIX signal handling stays with the host. `Qt.quit()` and `Qt.exit(code)` in it
  emit `quitRequested(code)` and do nothing else: the host may `destroy()` the session then.
- **Signals and values cross as copies**, in both directions: `on()` relays a
  document's signals (with all arguments) to a host callback, and objects and
  arrays arrive as new objects and arrays of the other engine. A function does
  not cross, nor does an object (`QObject`) the session made: `get`/`invoke` then
  give `undefined`, `set`/`load` `false`, and `.errorString` says why. A `QObject`
  of the host may go *in*, e.g. a socket as `ttyDevice`, and come out again; one
  you made with `new` is no longer garbage-collected after that, so end it with
  its `close()` or `destroy()`.
- **`setGlobal(name, value)`** gives the session a global variable, before `load()`: for
  what a singleton or an imported file needs, which see no property of the document.
- **Paths start at the document**: `require("./x")` and `importModule("./x")` in a
  loaded document look beside it, as in a script. For a document from elsewhere (`qrc:`), set
  `.rootDir` before `load()`.
- **`rootHas(url, property)`** tells what kind of document a file is, without running it: whether its
  root object has that property. A `Screen` has `ttyDevice`.
- **A live session keeps the process alive** (like a handler-`Worker`), so call
  `destroy()` — QML's own, which every object has: the session goes on the next
  turn of the event loop, so it may be called twice and inside an `on()` handler.
  Its timers, pending promises and open servers go with it.
- **One loop for all sessions.** Synchronous work in one session (a `Sql` query,
  a tight loop) freezes the others; push heavy work to a `Worker`.
- **Cap**: 16 live sessions by default; over it the constructor returns an
  invalid session with an `errorString` rather than throwing, so a server can
  refuse a connection gracefully. Override with `QOREJS_MAX_SESSIONS` (or
  `RuntimeOptions::maxSessions` when embedding).

## Error model

- **Argument errors** in wrappers throw `TypeError` (e.g. a non-callable passed
  to `setTimeout`).
- **Uncaught top-level exceptions** print a stack to stderr and exit 1, whatever
  was thrown (`throw "text"` too), in a `.js` and an `.mjs` script alike.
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
