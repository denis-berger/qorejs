# Modules

qorejs has two module systems over one resolution path: **CommonJS** (`require`,
the default in `.js`) and **ES modules** (`import` / `export`, in `.mjs` or via
`importModule`). Plus a `qore:<name>` scheme that loads the optional Qt-module
plugins.

## `require(path)`

CommonJS, Node-style. `require` returns a module's `module.exports`. Each module
gets its own `__filename`, `__dirname`, and a `require` bound to its own
directory.

### Resolution order

For a bare or relative `path`, qorejs searches in this order:

1. **Relative / absolute** — `./`, `../`, or `/`-absolute, resolved against the
   *calling module's* directory.
2. **`QOREJS_PATH`** — colon-separated directories from the environment.
3. **The install prefix** — `<exe-dir>/../lib/qorejs/js`, so a `cmake --install
   --prefix X` tree finds its own modules.
4. **Built-in default** — `/usr/lib/qorejs/js` (the same dir under a `/usr`
   install).

The modules qorejs ships install into a `qorejs/` subdirectory of that dir and
are required by the namespaced name. Inside the source tree, examples and
tests use the relative `require("../lib/cli")` instead.

| Module | |
|---|---|
| `qorejs/cli` | [command trees](15-cli.md): a CLI, a fullscreen view and a web page from one declaration |
| `qorejs/test` | tests in one file: `run(name, fn)`, `ok`, `equal`, `notEqual`, `deepEqual`, `throws`, `match`, and `summary()` at the end, which exits with 1 if one failed. `run()` does not wait for a promise; call `summary()` when the last one is settled |
| `qorejs/qr` | QR codes: `encode(text, level)`, then `render(code, {quiet, inverse})` for a terminal (`inverse` for one that writes light on dark) or `toSvg(code, scale)` |
| `qorejs/bluez-advertisement`, `qorejs/bluez-gatt`, `qorejs/bluez-agent` | Bluetooth over BlueZ, only with the `Qore.DBus` plugin; see [the `Qore` namespace](06-qore-namespace.md) |

For each candidate it tries the path as-is, then with `.js`, then `.json`
appended. Modules are cached by **realpath** (so two paths to the same file
share one module instance).

`.json` files are `JSON.parse`'d and returned directly; `.js` files are wrapped
in the usual CommonJS factory:

```js
(function (exports, module, __filename, __dirname, require) {
    /* your script */
})
```

```js
// lib/greet.js
module.exports = function (name) { return "hi " + name }

// app.js (in the same dir)
const greet = require("./greet")
print(greet("world"))
```

## The `qore:<name>` scheme

`require('qore:<name>')` loads a first-party **plugin**, one of the optional
`Qore.*` bindings in the table below. It bypasses file resolution
entirely: qorejs dlopens the plugin under its QML import paths and returns a
namespace of `Q`-prefixed constructors, installing **no globals**.

```js
const Net = require("qore:network")
const sock = new Net.QTcpSocket()
```

| `require(...)` | Plugin | Needs |
|----------------|--------|-------|
| `'qore:network'` | `Qore.Network` | Qt Network |
| `'qore:sql'`     | `Qore.Sql`     | Qt Sql |
| `'qore:dbus'`    | `Qore.DBus`    | Qt DBus |
| `'qore:serial'`  | `Qore.Serial`  | Qt SerialPort |
| `'qore:httpserver'` | `Qore.HttpServer` | Qt HttpServer, Qt WebSockets |
| `'qore:bluetooth'` | `Qore.Bluetooth` | Qt Bluetooth (BLE central; BlueZ D-Bus backend on Linux) |
| `'qore:jlink'`   | `Qore.JLink`   | Qt Network (SEGGER's `libjlinkarm.so` is dlopen'd at runtime, never linked) |
| `'qore:lognet'`  | `Log.Net` (see [Logging](14-logging.md#network-sink-networkbackend)) | Qt Network |

If a plugin isn't shipped in the build (its `QOREJS_BUILD_*` was `OFF`),
`require` throws at the call site. The same bindings are also available
declaratively in QML as `import Qore.Network` etc. — see
[The Qore namespace](06-qore-namespace.md).

## ES modules

`engine.evaluate()` (JS mode) rejects `import` / `export` as a syntax error.
ES module code runs only via `engine.importModule()`, which is what `.mjs` mode
and the [`importModule`](03-globals.md) global use.

```js
// loaded at runtime from a .js script:
const mod = importModule("./lib/util.mjs")
print(mod.default)        // the default export
print(mod.helper)         // a named export
```

```sh
qorejs app.mjs            # run an ES module directly
```

A relative path starts at the module that calls `importModule`, if `require`
loaded it, else at the main script. An ES module cannot say where it is: use
static `import` there, which is relative to it.

Load each file with one loader: importing a file that already runs as a script
(the main script, or one loaded with `require`) throws a `TypeError`.

## Notes

- `.json` modules are parsed, not executed; a parse error throws and is not
  cached.
- Cycles: a `require`'d module's `module.exports` is cached *before* its body
  runs (so a circular require gets the partially-built exports), then replaced
  with the final value afterwards — the standard CommonJS behavior.
- See also: `examples/require-demo.js`, `examples/esm-demo.mjs`,
  `examples/esm-app.mjs`, `examples/csv-to-sqlite.js` (`qore:sql`),
  `examples/http-get.js` (`qore:network`).
