# Runtime globals

These are the globals qorejs adds beyond what `QQmlEngine` already provides
(`console`, `print`, `Qt.*` including `Qt.exit()`, `JSON`, property bindings).

## Script identity

| Global | |
|--------|---|
| `argv` | `string[]` — script args. `argv[0]` is the script path (Node convention); `argv[1..]` are the args passed after it. |
| `__filename` | `string` — absolute path of the current script (`"<eval>"` under `-e`). |
| `__dirname` | `string` — directory of `__filename`. |

`__filename` / `__dirname` are per-module (each `require`'d module gets its
own), matching Node.

```js
print("running", __filename)
print("args:", argv.slice(1).join(", "))
```

## `exit(code = 0)`

Requests process exit with `code`. Two things to know:

- **Deferred.** `exit()` schedules the exit for the next event-loop turn, so
  code *after* an `exit()` call still runs to completion of the current
  synchronous block. (It has to defer — Qt's `QCoreApplication::exit()` is a
  no-op before the loop starts.) If you need an *immediate* terminal exit (code
  after it must not run), use [`QCommandLineParser.process()`](09-cli-args.md),
  not `exit()`.
- **Sticky.** The first `exit(code)` wins; later calls (including the implicit
  clean exit) can't change the code.

In QML, use `Qt.exit(code)` instead — the `Qore` / `Tui` modules are
host-agnostic and `qoreml` defines no `exit()` global.

## Timers

| Global | |
|--------|---|
| `setTimeout(fn, ms, ...args)` | one-shot; returns an integer **handle**. Extra `args` are forwarded to `fn`. The longest delay is 2^31−1 ms (24.8 days); a longer one is cut to that. |
| `setInterval(fn, ms, ...args)` | repeating; returns a handle. |
| `clearTimeout(handle)` / `clearInterval(handle)` | cancel (the two share one cancel path — either clears either). |

The handle is a plain integer id, not an object. Pending timers keep the event
loop alive ([auto-quit](07-async.md#auto-quit)).

```js
const h = setInterval(function () { print("tick") }, 1000)
setTimeout(function () { clearInterval(h) }, 6000)   // stop after 6 ticks
```

## Signals

Qt signals are plain object methods: connect a JS function with `.connect()` and
disconnect with `.disconnect()`. Two helpers build on that:

### `signalToPromise(obj, signalName) -> Promise`

Resolves the first time `signalName` fires on `obj`, with the signal's arguments
as an array. Handy for turning a one-shot Qt signal into `await`-style flow
(remember: [no `async`/`await` syntax](07-async.md#v4-quirks) — use `.then`):

```js
const p = new QProcess()
p.start("uname", ["-a"])
signalToPromise(p, "finished").then(function () {
    print(p.readAllStandardOutput().toString())
    exit(0)
})
```

If `obj` has no such signal the promise is rejected with a `TypeError`. That is
silent unless you handle it: add a `.catch` while you write the script.

### `onSignal(name, callback)`

Bridges a **POSIX signal** to a JS callback (async-safe via a self-pipe). `name`
is one of `SIGTERM`, `SIGINT`, `SIGHUP`, `SIGUSR1`, `SIGUSR2`. Re-registering for
the same signal replaces the callback. Throws when the process has no file
descriptor left for it; the signal then keeps its default effect. An open `Screen`
leaves your handler alone: `exit()` in it restores the terminal. A signal without a
handler ends the process, and the terminal is restored as well.

```js
onSignal("SIGHUP", function () { reloadConfig() })   // live reload
onSignal("SIGINT", function () { cleanup(); exit(0) })
```

See [Async & the event loop](07-async.md) for the multi-arg-signal gotcha and
why `.then` chains need an explicit `exit(0)`.

## `importModule(path) -> namespace`

Dynamically loads an ES module (`.mjs`) and returns its namespace. Resolution
mirrors `require` (relative → `QOREJS_PATH` → built-in default), probing `.mjs`
then `.js`. What the module throws while it runs is thrown here, on every call. See [Modules](04-modules.md#es-modules).

## `addImportPath(dir)`, `importPaths()`

`addImportPath(dir)` adds a folder in which `import Name` looks for QML modules, in front
of the others, for documents loaded after the call; a relative path counts from the current
folder. `importPaths()` returns all of them, first one first. For a folder known before the
start, `$QML_IMPORT_PATH` is enough ([Running](02-running.md)).

```js
addImportPath(__dirname + "/modules")          // modules/Gauges/qmldir
const c = Qt.createComponent("panel.qml")      // import Gauges
```

## `repl`

The shared REPL evaluation core — `repl.evaluate`, `repl.evaluateLogged`,
`repl.isComplete`, `repl.complete`, `repl.signature`. It powers `qorejs -i` and
is exposed so a custom front-end (telnet, socket, embedded) can reuse the same
evaluator. See [The REPL](08-repl.md).

## Notes

- `console`, `print`, `Qt.*` (incl. `Qt.exit()`, `Qt.binding()`), `JSON`, and
  property bindings come from `QQmlEngine` — they are not qorejs additions and
  aren't listed here.
- See also: `examples/argv.js`, `examples/countdown.js`,
  `examples/timer-objects.js`, `examples/signal-handler.js`,
  `examples/reload-on-sighup.js`, `examples/timestamp.js`.
