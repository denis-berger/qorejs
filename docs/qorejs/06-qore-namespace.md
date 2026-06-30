# The `Qore` namespace

`Qore` is qorejs's own URI — the place for things that aren't a Qt class but
that a system script needs. It has two coexisting halves, plus the optional
plugin modules:

1. **Stateless singletons** — `Sys`, `Crypto`, `Bytes`, `Fs`, `Mime`.
   Host-portable (pure QtCore+Qml), so they run under any QML host. In qorejs
   they're also aliased to bare JS globals (`Sys.getenv()` works in JS).
2. **qorejs-only async types** — `Qore.Process` and `Qore.FileSystemWatcher`,
   the declarative QML forms of `QProcess` / `QFileSystemWatcher` (qorejs-only,
   because they keep the event loop alive).
3. **Optional plugin modules** — `Qore.Network` / `Sql` / `DBus` / `Serial`,
   each a dlopen'd plugin with two doors: `require('qore:<name>')` in JS and
   `import Qore.<Name>` in QML.

## Stateless singletons

All five are singletons — call methods directly on the name, no `new`.

### `Sys` — environment & process

| Method | |
|--------|---|
| `Sys.pid` | *(property)* process id |
| `Sys.env()` | `object` — whole environment snapshot |
| `Sys.getenv(key, def="")` | one var; `def` only when **unset** (an empty string is a real value) |
| `Sys.setenv(key, value)` / `Sys.unsetenv(key)` | mutate the environment |
| `Sys.cwd()` / `Sys.chdir(path)` | current dir / change it |
| `Sys.which(name[, paths])` | path to an executable, or `""` |
| `Sys.hostname()` | machine host name |

### `Crypto` — random

| Method | |
|--------|---|
| `Crypto.randomUUID()` | RFC 4122 v4 UUID (no braces) |
| `Crypto.randomBytes(n)` | `n` crypto-seeded bytes → `ArrayBuffer` |
| `Crypto.randomInt(hi)` / `Crypto.randomInt(lo, hi)` | uniform int in `[lo, hi)` |
| `Crypto.randomDouble()` | uniform `[0, 1)` |

### `Bytes` — base64 / hex / compress

Inputs accept an `ArrayBuffer` or a string; binary outputs come back as
`ArrayBuffer`.

| Method | |
|--------|---|
| `Bytes.toBase64(data)` / `Bytes.toHex(data)` | encode → string |
| `Bytes.fromBase64(s)` / `Bytes.fromHex(s)` | decode (lenient) → `ArrayBuffer` |
| `Bytes.compress(data, level=-1)` / `Bytes.uncompress(data)` | Qt-framed zlib — **not** gzip/raw-zlib interop (qorejs↔qorejs round-trips only) |

### `Fs` — filesystem ops

High-level helpers over `QDir` / `QFile`. All return `bool` (never throw).
Hidden files are included; `.` / `..` are not; symlinks aren't followed in
`walk` / `copyTree`.

| Method | |
|--------|---|
| `Fs.list(dir[, filters])` | entry **names** (one level) |
| `Fs.walk(dir[, filters])` | recursive **file paths** (no dirs), sorted |
| `Fs.glob(pattern)` | matched **paths** (`Fs.glob("/etc/*.conf")`) |
| `Fs.copy(src, dst)` / `Fs.move(src, dst)` | single file (move works on dirs too) |
| `Fs.remove(path)` / `Fs.removeTree(dir)` | file / recursive dir |
| `Fs.copyTree(src, dst)` | recursive copy (symlinks copied as files) |
| `Fs.mkpath(dir)` | create dir and parents |

### `Mime` — MIME types

Lookup returns an object `{ name, comment, iconName, suffixes[], preferredSuffix,
parentMimeTypes[], valid }`; an unknown type has `valid: false`.

| Method | |
|--------|---|
| `Mime.mimeTypeForFile(path)` | filename + content sniff |
| `Mime.mimeTypeForName(name)` | by canonical name (`"text/plain"`) |
| `Mime.mimeTypeForData(bytes)` | from bytes (`ArrayBuffer`) |
| `Mime.suffixForType(name)` | preferred suffix, or `""` |

> Return caveat: methods returning `QStringList` (e.g. `Fs.walk`) are **not** JS
> arrays — `Array.isArray()` is `false`. Use `.length` and indexing, not
> `.map` / `.join`. See [Binary data](10-binary-data.md).

## qorejs-only async types

These are the declarative QML forms of `QProcess` and `QFileSystemWatcher`, on
the bare `Qore` URI. They keep qorejs's event-loop tracker alive, so they're
qorejs-only (not in `qoreml`).

| QML element | Wraps | Use |
|-------------|-------|-----|
| `Process` | `QProcess` | `Process { program: "…"; args: […]; onFinished: … }` |
| `FileSystemWatcher` | `QFileSystemWatcher` | `FileSystemWatcher { paths: […]; onFileChanged: … }` |

(In JS you just use `new QProcess()` / `new QFileSystemWatcher()` directly — see
[The Qt surface](05-qt-surface.md).)

## Optional plugin modules

Each is a separate `.so`, loaded on demand. An image ships only the Qt libs it
uses (each gated by a `QOREJS_BUILD_*` / `BR2_PACKAGE_QOREJS_*` toggle — see
[Packaging](12-buildroot.md)). Two doors:

- **JS** — `require('qore:<name>')` returns a namespace of `Q`-prefixed
  constructors (e.g. `Net.QTcpSocket`). Installs no globals.
- **QML** — `import Qore.<Name>` exposes declarative elements with the `Q`
  dropped (e.g. `TcpSocket`).

### `Qore.Network`

Sockets, HTTP, host/network info.

| JS (`require('qore:network')`) | QML (`import Qore.Network`) |
|--------------------------------|-----------------------------|
| `QTcpSocket`, `QTcpServer`, `QUdpSocket` | `TcpSocket`, `TcpServer`, `UdpSocket` |
| `QNetworkAccessManager`, `QNetworkRequest` | `NetworkAccessManager`, `NetworkRequest` |
| `QNetworkInterface` (singleton: `allInterfaces()`, `allAddresses()`) | — |
| `QHostInfo` (async `lookup(name)` / `reverse(addr)` → Promise) | — |

`QNetworkReply` is enum-access only (instances come from a `NetworkAccessManager`).

### `Qore.Sql`

| JS (`require('qore:sql')`) | QML (`import Qore.Sql`) |
|-----------------------------|-------------------------|
| `QSqlDatabase` (statics `addDatabase(driver)`, `drivers()`, `isDriverAvailable(name)`) | `SqlDatabase` |
| `QSqlQuery` (`prepare`, `exec`, `next`, `value`, …) | `SqlQuery` |

### `Qore.DBus`

| JS (`require('qore:dbus')`) | QML (`import Qore.DBus`) |
|-----------------------------|-------------------------|
| `QDBusInterface` (call methods on a bus service) | `DBusInterface` |

### `Qore.Serial`

| JS (`require('qore:serial')`) | QML (`import Qore.Serial`) |
|--------------------------------|---------------------------|
| `QSerialPort` (baud/parity/stop bits, `QSerialPort.*` enum values) | `SerialPort` |
| `QSerialPortInfo` (singleton: `availablePorts()`, `availablePortNames()`) | `SerialPortInfo` |

## Notes

- The singletons (`Sys` / `Crypto` / `Bytes` / `Fs` / `Mime`) are **stateless**
  — no `new`, no retained state; safe to call freely.
- In qorejs, `Sys` / `Crypto` / `Bytes` / `Fs` / `Mime` are bare globals too
  (`Sys` works without `Qore.`); in QML or `qoreml`, reach them as `Qore.Sys`
  etc. after `import Qore`.
- See also: `examples/sysenv.js`, `examples/cpuinfo.js`,
  `examples/sqlite-demo.js`, `examples/csv-to-sqlite.js`, `examples/http-get.js`,
  `examples/udp-logger.js`, `examples/dbus-query.js`, `examples/serial-loopback.js`.
