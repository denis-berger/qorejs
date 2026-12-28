# The Qt surface

The bulk of qorejs's API is just Qt — exposed as JS globals. This page is an
**index of what's exposed**, plus the places where the qorejs wrapper differs
from stock Qt (an added constructor, a renamed method, an enum mirror). For the
methods themselves, read the Qt documentation for the class.

> Every class below is a JS global: `new QFile(path)`, `QSysInfo.kernelVersion()`,
> `QIODevice.ReadOnly`, etc.

## How classes are wrapped

Most QObject-derived Qt classes are subclassed directly (`class JsFile : public
QFile`) and given the `Q_INVOKABLE` constructor(s) stock Qt lacks, so you can
`new` them from JS. **Value types** (`QDir`, `QUrl`, `QDateTime`, …) are wrapped
as a `QObject` holding the value as a member (not a `Q_GADGET` — gadget value
semantics wouldn't persist mutations back to the JS object). **Static-utility**
classes (`QSysInfo`, `QStandardPaths`) are exposed as non-instantiable
singletons. A couple are **enum-only** mirrors (`QIODevice`).

The practical effect: a wrapped instance behaves like the Qt object, but only
`Q_INVOKABLE` / `Q_PROPERTY` / slot members are visible to JS — so some methods
are re-exposed as `Q_INVOKABLE` forwarders.

## Files & filesystem

| Global | Notes |
|--------|-------|
| `QFile` | added ctors `QFile()` / `QFile(path)`; file methods re-exposed (`open`, `readAll`, `readLine`, `write`, `seek`, …). |
| `QSaveFile` | atomic write — `open(mode)`, `write`, then `commit()` (or `cancelWriting()`). |
| `QTemporaryFile` | `open()` returns an auto-named temp file; `autoRemove` defaults on. |
| `QTemporaryDir` | `path()`, `autoRemove`, `remove()`. |
| `QDir` | added ctors; `entryList`, `mkdir` / `mkpath`, `removeRecursively`, `exists`, …; `Filter` / `SortFlag` enums mirrored. |
| `QFileInfo` | stat-like: `size`, `isFile()` / `isDir()`, `lastModified()`, `permissions`, … Keeps what it read first; `refresh()` looks again, `setCaching(false)` always does. |
| `QStorageInfo` | mounted volumes via an index API (V4 can't marshal `QList<QStorageInfo>`): `mountedVolumesCount()` + `mountedVolume(i)`, plus `root()`. |
| `QFileSystemWatcher` | async — watch paths, get `fileChanged` / `directoryChanged` signals. Keeps the loop alive while watching. A file that is deleted, or replaced by another (as most editors save), is no longer watched: `addPath()` it again in the handler. |
| `QTextStream` | construct on a device: `new QTextStream(fileObj)`; `readLine`, `readAll`, `write`, `seek`, `atEnd`. Keeps the device from being collected, but does not own it: go on using it, or put another stream on it. |
| `QIODevice` | **enum-only** (not instantiable) — `QIODevice.ReadOnly`, `.WriteOnly`, `.Text`, etc. for `open()` modes. |

```js
const f = new QFile(path)
if (!f.open(QIODevice.ReadOnly | QIODevice.Text)) exit(1)
const ts = new QTextStream(f)
while (!ts.atEnd()) print(ts.readLine())
f.close()
```

> `QFile.atEnd()` returns `true` immediately on `/proc` files — loop on
> `readLine()` with a length check instead.

## Processes

| Global | Notes |
|--------|-------|
| `QProcess` | `start(prog[, args])`, `waitForFinished()`, `readAllStandardOutput()` / `readAllStandardError()`, `canReadLine()` / `readLine()` / `readAll()` (standard output, or what `setReadChannel(1)` chose), `write`, `exitCode`, `state`; `startDetached(prog[, args[, dir]])` with the environment, directory and files set before. `setEnvironment({…})` replaces the whole environment; a `null` value leaves a variable out. A running process is not collected when the script drops it, and does not keep the script running; enums `ProcessState`, `ExitStatus`, `ProcessError`, `ProcessChannelMode` mirrored. Also declarative as `Process {}` in QML (`import Qore`). |

## System

| Global | Notes |
|--------|-------|
| `QSysInfo` | singleton — `machineHostName()`, `kernelVersion()`, `kernelType()`, `productType()` / `productVersion()`, `currentCpuArchitecture()`, `machineUniqueId()` (→ ArrayBuffer). |
| `QStandardPaths` | singleton — `writableLocation(type)`, `standardLocations(type)`, `findExecutable(name)`, `locate(type, file)`; `StandardLocation` enum (e.g. `AppLocalDataLocation`, `ConfigLocation`). |
| `QSettings` | persistent config — `new QSettings("Org", "App")` or `new QSettings(path, QSettings.IniFormat)`; `setValue` / `value` / `remove`, `beginGroup`, arrays; `Format` (`NativeFormat`, `IniFormat`), `Status` enums. Values are what JSON has, a `Date` or bytes; from an INI file numbers and booleans come back as text. |

## Time

| Global | Notes |
|--------|-------|
| `QDateTime` | ctors incl. `QDateTime(isoString)`. **`format(fmt)`** — renamed from `toString(fmt)` (the `toString()`-vs-`toString(fmt)` overload shape mis-dispatched in V4). Bare `toString()` still returns ISO. `addDays(n)`, `addMonths(n)`, `addSecs(n)`, … change the object and return nothing, unlike Qt's. `secsTo(other)` takes a `QDateTime` or seconds since 1970. |
| `QElapsedTimer` | monotonic — `start()`, `restart()`, `elapsed()` (ms), `nsecsElapsed()`, `hasExpired(ms)`. |
| `QTimer` | `new QTimer()`; `start(ms)` / `start()` / `stop`, `isActive`, `singleShot` / `interval`; `timeout` signal. A time outside 0…2147483647 ms throws a `RangeError`. Keeps the loop alive while running. |

## Strings & parsing

| Global | Notes |
|--------|-------|
| `QRegularExpression` | ctors incl. `(pattern, options)`; `match(s)` → bool, `capture(s)` → `QStringList` (index 0 = whole match), `allCaptures`, `split`, `replace`; `PatternOption` enum. |
| `QUrl` | `new QUrl(str)`; `scheme` / `host` / `path` / `query`, `toLocalFile`, `isValid`; `setUrl(str, mode)` with a `ParsingMode`, `url(options)` / `toDisplayString(options)` with `UrlFormattingOption` flags. |

## Locale & formatting

| Global | Notes |
|--------|-------|
| `QLocale` | value type — `new QLocale()` (system) or `new QLocale("de_DE")`. `formatNumber(n[, precision])`, `toCurrencyString(n)`, `formatDateTime(msSinceEpoch[, fmt])`; `toInt(s)` / `toDouble(s)` parse; `decimalPoint`, `groupSeparator`, `currencySymbol`, `name`, `bcp47Name`, `language`, `country`. **Number overloads are `double`-only** — V4 has no integer type, so a `qint64`-vs-`double` pair can't disambiguate (quirk #11 corollary); pass numbers, integer-valued ones route internally. |

## Serialization & streams

Value-type globals for binary and XML (de)serialization — each holds a backing
`QByteArray` you read out at the end.

| Global | Notes |
|--------|-------|
| `QDataStream` | typed, endian-aware pack/unpack. `new QDataStream()` (write) or `new QDataStream(bytes)` (read). `writeInt8/16/32/64`, `writeUInt*`, `writeFloat` / `writeDouble`, `writeBytes(buf)`; matching `readInt*` / `readUInt*` / `readFloat` / `readDouble` / `readBytes(len)` (what is there, at most `len`); `atEnd`, `pos`, `size`, `skip(n)`, `status()` / `resetStatus()`, `bytes()` → `ArrayBuffer`; `ByteOrder` (`BigEndian` / `LittleEndian`) + `Status` enums. **Primitive ops only** — no Qt-framed `<<` on containers/strings. 64-bit and `uint32` values pass as JS `double` (precision caveat above 2⁵³). |
| `QXmlStreamReader` | pull cursor. `new QXmlStreamReader(str)` (or bytes); `readNext()` / `readNextStartElement()` / `readElementText()`, `tokenType()`, `name()`, `text()`, `attributes()` → object (a name with a prefix keeps it: `xml:lang`), `isStartElement()` / `isEndElement()` / …, `atEnd()`, `hasError()` / `error()` / `errorString()`, `lineNumber` / `columnNumber`; `TokenType` / `Error` enums (Qt6's non-contiguous values are mirrored verbatim — `StartDocument=2`, `StartElement=4`, …). |
| `QXmlStreamWriter` | `new QXmlStreamWriter()`; `writeStartDocument()`, `writeStartElement(name)` / `writeEndElement()`, `writeAttribute(k, v)`, `writeCharacters(t)`, `writeTextElement(name, t)`, `writeCDATA`, `writeComment`, `setAutoFormatting(bool)`; read the result with `asString()` or `bytes()` → `ArrayBuffer`. |

## Crypto

| Global | Notes |
|--------|-------|
| `QCryptographicHash` | streaming: `new QCryptographicHash(algo)`, `addData(bytes)`, `result()` / `resultHex()`, `reset()`. Data is an `ArrayBuffer`, a typed array, an array of byte values or a string (UTF-8); anything else throws a `TypeError`. **One-shot statics** `QCryptographicHash.hash(data, algo)` / `.hashHex(...)`; `Algorithm` enum (`Sha256`, `Md5`, `Sha512`, …); one there is none throws a `TypeError`. |
| `QMessageAuthenticationCode` | HMAC, same shape: `new QMessageAuthenticationCode(algo, key)`, `setKey(key)`, `addData(bytes)`, `result()` / `resultHex()`, `reset()`. **One-shot statics** `QMessageAuthenticationCode.hash(message, key, algo)` / `.hashHex(...)`. `algo` is a `QCryptographicHash` value (`QCryptographicHash.Sha256`). Without a key `result()` throws; an empty key that is meant is `setKey("")`. |

`QByteArray` results come back as `ArrayBuffer` — see
[Binary data](10-binary-data.md).

## CLI arguments

`QCommandLineParser` and `QCommandLineOption` are exposed for argument parsing,
with `process()` providing auto-help / `--version` and a terminal hard-exit. See
[CLI arguments](09-cli-args.md).

## Concurrency

`Worker` runs a script on a background thread (its own engine), communicating by
JSON-serialized messages. See
[Async & the event loop → Worker](07-async.md#worker).

## Enum singletons: `Key` and `Mod`

`Key` and `Mod` mirror the key/modifier codes used by the `Tui` input widgets
and key handlers — e.g. `Key.Enter`, `Key.Escape`, `Key.F1`, and
`Mod.Ctrl` / `Mod.Shift` / `Mod.Alt` / `Mod.Meta`. OR them as bit flags.

## Where classes differ

Names follow the Qt class behind each wrapper, so they are not the same everywhere:

| | |
|---|---|
| A failure is signalled as | `errorOccurred`; by `WebSocket` and `RttSession` as `error` |
| `listen()` returns | a bool (`QTcpServer`), the port or 0 (`HttpServer`) |
| `lastError()` returns | a map with `text` (SQL), a string (`QDBusConnection`, `QDBusInterface`) |
| `readLine(max)` | files and `QTextStream` take a maximum; sockets, serial ports and processes do not |

## Notes

- Optional Qt modules (Network, Sql, DBus, SerialPort, HttpServer, Bluetooth) are **not** eager
  globals — they live behind the `qore:<name>` plugins. See
  [The Qore namespace](06-qore-namespace.md).
- Enums: a wrapper that *subclasses* the enum-owning Qt class inherits its
  `Q_ENUM`s directly; a wrapper with no inheritance path to the owner mirrors
  them with a fresh `Q_ENUM` (same names Qt uses).
- See also: `examples/hash-file.js`, `examples/atomic-write.js`,
  `examples/settings.js`, `examples/sysinfo.js`, `examples/stat.js`,
  `examples/ls.js`, `examples/run.js`, `examples/timestamp.js`,
  `examples/url-parse.js`, `examples/with-tempdir.js`,
  `examples/locale-table.js`, `examples/xml-config.js`.
