# Additional JS bindings — prioritized roadmap

Status: design note. No version assignment. Feeds incremental binding work.

## Landed (2026-06) — CLI arg parsing (off the numbered list)

`QCommandLineParser` + `QCommandLineOption` landed in `lib/qt-bindings/`
(`js-command-line-option.{h,cpp}`, `js-command-line-parser.{h,cpp}`),
registered as eager Core+Qml globals in `register-all.cpp`. Value-type
wrappers (QObject-with-member, like `js-dir`/`js-elapsed-timer`). `process(argv)`
is auto-help: `--help`/`--version` → stdout + exit 0, parse error → stderr +
exit 1, routed through the sticky `exit()` global so a trailing `exit(0)` can't
override the code. Built on `parse()` + the public `helpText()` — NOT Qt's
`process()`/`showHelp()` (both `Q_NORETURN`, both call `QCoreApplication::exit`,
a no-op pre-exec per quirk #7). `QCommandLineOption` needs an explicit 3-arg
ctor (V4 ignores C++ default args, quirk #15). Same-arity (string-vs-array)
ctor overloads dispatch fine on 6.8.2 (quirk #11). `QCommandLineParser::isSet()`
`qWarning`s on unregistered names, so `process()` tracks whether help/version
were added before consulting them. Reachable from QML under qorejs (`argv`
resolves — `examples/hello.qml`); `process()` with no args falls back to
`QCoreApplication::arguments()`. Tests: `tests/test-command-line-parser.{js,sh}`.

## Landed (2026-06)

The first host-portable batch shipped as the **`lib/qore-qml` plugin** (pure
QtCore+Qml, zero qore-core — loads in any QML host like `Tui`), with the qorejs
host aliasing the same singleton instances to bare JS globals (one backing
object, two seams — see Addendum). Delivered as `QML_SINGLETON`s:

- **`Sys`** — #1 (`env`/`getenv`/`setenv`/`unsetenv`, `cwd`/`chdir`, `pid`,
  `hostname`) + #7 (`which`).
- **`Crypto`** — #2 (`randomUUID`) + #3 (`randomBytes`/`randomInt`/`randomDouble`).
- **`Bytes`** — #5 (`toBase64`/`fromBase64`/`toHex`/`fromHex`/`compress`/`uncompress`).
- **`Fs`** — #4 glob/walk (`list`/`walk`/`glob` over `QDir`/`QDirIterator`):
  single-level listing, recursive file walk, glob-pattern matching. Materializes
  to a JS array; missing dirs yield `[]`; hidden entries included; symlinks not
  followed during `walk`.

Reachable as `Sys.*` etc. in `.js` (qorejs global) and via `import Qore` in any
QML host (`qorejs` QML mode, `qoreml`, `qml`). Tests: `tests/test-qore-singletons.{js,qml}`.

**#6 DNS + interfaces** landed separately as **qorejs JS globals** (NOT in the
host-portable plugin — they need QtNetwork, and DNS retains the `EventTracker`).
They live in `lib/qt-bindings/` (`register-all.cpp`) as Q-prefixed utilities like
`QSysInfo`/`QStandardPaths`:

- **`QNetworkInterface`** — `allInterfaces()` (array of `{name, hardwareAddress,
  index, mtu, flags{…}, addresses[{ip,netmask,broadcast,prefixLength}]}`) +
  `allAddresses()`. Synchronous, local-only.
- **`QHostInfo`** — async `lookup(name)` / `reverse(addr)` returning Promises
  (tracker-retained; Promise wrap via JS shim, V4 static-dispatch quirk) + sync
  `localHostName()` / `localDomainName()`.

Tests: `tests/test-host-info.js` (offline-safe — only `/etc/hosts` names).

**Tier-2 cheap trio (#8, #10, #12)** landed (2026-06):

- **#8 high-level fs** — extended the host-portable **`Fs`** singleton
  (`lib/qore-qml/qore-fs.*`) with `copy`/`move`/`remove`/`removeTree`/`copyTree`/
  `mkpath` (shutil/os.makedirs ergonomics; bool-returning, no throw). `copyTree`
  is a small recursive helper (QtCore has no copy-tree).
- **#10 MIME** — new host-portable **`Mime`** singleton (`lib/qore-qml/qore-mime.*`,
  `QMimeDatabase`, pure QtCore): `mimeTypeForFile`/`mimeTypeForName`/
  `mimeTypeForData`/`suffixForType`, returning a JS object
  `{name,comment,*IconName,suffixes,preferredSuffix,parentMimeTypes,valid}`.
  Aliased to the `Mime` JS global alongside `Sys`/`Crypto`/`Bytes`/`Fs`.
- **#12 monotonic clock** — **`QElapsedTimer`** JS global
  (`lib/qt-bindings/js-elapsed-timer.h`, value-type-as-member,
  `start`/`restart`/`elapsed`/`nsecsElapsed`/`isValid`/`invalidate`/`hasExpired`).
  JS-global-only (like the other instantiable Core value-types); the
  singleton-alias seam doesn't cover `new`-able declarative types.

Tests: extended `tests/test-qore-singletons.{js,qml}` (Fs high-level + Mime,
incl. host-portable `import Qore` proof) + new `tests/test-elapsed-timer.js`.

**Async-type migration — RESOLVED** (was deferred here; closed by
`plans/done/013-qt-bindings-modular.md`). The optional-Qt-module types
(`TcpSocket`/`TcpServer`/`UdpSocket`/`NetworkAccessManager`/`DBusInterface`,
joining `SerialPort`) now live in dlopen'd `Qore.*` plugins — the
`qorejs_register_module(engine, tracker)` entrypoint receives the tracker
pointer, so the async-type tracker IS portable across the plugin boundary.
Only the QtCore async types (`Process`, `FileSystemWatcher`) remain
imperatively registered by qorejs (`register-qml-bindings.cpp`), coexisting
with the singleton plugin on the same `Qore` URI. The legacy Q-prefixed
globals (`QSysInfo`, `QStandardPaths`, `QCryptographicHash`) are untouched
alongside the new namespaces.

## Why this exists

qorejs is a **Python-replacement for system scripting on Buildroot/RPi embedded
targets**, under the rule "the JS API surface is Qt's API surface." The current
binding set (`lib/qt-bindings/`, wired in `register-all.cpp`) already covers file
I/O, `QProcess`, TCP/UDP/HTTP/D-Bus networking, SQL, crypto-hash, settings,
dates, regex, and concurrency (`QTimer`/`Worker`). This note answers: **what to
bind next, and in what order.**

## Method

Corpus = the modules a Python stdlib / Node core *system script* reaches for most
often, ranked for the **embedded-sysadmin** use case (not raw stdlib parity).
A candidate survives only if it is **not already native to JS** and **not already
covered** by an existing binding, and it maps onto a **concrete Qt class**.

Excluded as **native JS** (pure-JS, out of scope): `json`, `math`,
`collections`, `itertools`, `functools`, `argparse`, `csv`, `textwrap`,
`string`, `copy`, `base85`.

Excluded as **already covered**: `datetime`→`QDateTime`, `re`→`QRegularExpression`,
`subprocess`→`QProcess`, `sqlite3`→`QSqlDatabase`/`QSqlQuery`,
`hashlib`→`QCryptographicHash`, `configparser`/`ini`→`QSettings`,
socket streams→`QTcpSocket`/`QUdpSocket`, HTTP client→`QNetworkAccessManager`,
`signal`→`onSignal`, `threading`/`multiprocessing`→`Worker`,
`platform`→`QSysInfo`, `tempfile`→`QTemporaryFile`/`QTemporaryDir`,
`pathlib`/`os.path`→`QFileInfo`/`QDir`, `urllib.parse`→`QUrl`.

Each surviving need is sorted by **value × low binding effort**. New Qt-module
dependencies are allowed but flagged (Tier 3), because `QtSerialPort` is a
top-tier embedded need despite not being in today's linked set
(`Core`+`Qml`+`Network`+`DBus`+`Sql`).

Effort key: **S** ≈ one small wrapper pair / shim; **M** ≈ wrapper with state or
async; **L** ≈ multi-class or streaming API.

---

## Tier 1 — high value, clean mapping, small wrappers (build first)

| # | Replaces (py / node) | Qt class | Wrapper kind | Effort |
|---|---|---|---|---|
| 1 | `os.environ`, `os.getcwd`/`chdir`, `os.getpid`, `process.env`/`cwd`/`pid` | `QProcessEnvironment` + `QDir::current`/`setCurrent` + `QCoreApplication::applicationPid` | `process`-like global / `QProcessEnvironment` wrapper | S |
| 2 | `uuid`, `crypto.randomUUID` | `QUuid` | value-type (member) + static `createUuid` shim | S |
| 3 | `random`, `secrets`, `crypto.randomBytes` | `QRandomGenerator` | static-utility QObject | S |
| 4 | `glob.glob`, `os.walk`, `fs.readdir({recursive})` | `QDirIterator` | QObject wrapper → returns array | M |
| 5 | `base64`, hex, `Buffer.toString('base64')`, `zlib` | `QByteArray` ops (`toBase64`/`fromBase64`/`toHex`/`qCompress`) | static helper singleton | S |
| 6 | `socket.gethostbyname` (DNS), `os.networkInterfaces` | `QHostInfo` + `QNetworkInterface` | static-utility QObject(s); DNS async → tracker + promise | M |
| 7 | `shutil.which` | `QStandardPaths::findExecutable` | extend existing `js-standard-paths` | S |

### Detail

**1. Environment / process info.** The single biggest gap. Almost every system
script reads `os.environ` / `process.env`, the cwd, or the pid. Qt has no
`process` global today (grep-confirmed: only `argv`/`__filename`/`__dirname`
exist). Bind a small `process`-shaped object: `process.env` (snapshot of
`QProcessEnvironment::systemEnvironment().toStringList()` into a JS object, plus
`getenv`/`setenv` via `qputenv`), `process.cwd()`/`chdir()`
(`QDir::currentPath`/`setCurrent`), `process.pid`
(`QCoreApplication::applicationPid`), `process.platform`/`arch` (defer to
`QSysInfo`). Keep it thin; do not reimplement Node's full `process`. *Risk:* the
name `process` must not collide with QML host globals — confirm at registration.

**2. UUID.** `uuid4()` / `randomUUID()` are everywhere (ids, temp names, idempotency
keys). `QUuid` is a value type → wrap as QObject-with-member (CLAUDE.md value-type
pattern), expose `toString()`, plus a static shim `QUuid.createUuid()` /
`createUuidV5(ns, name)` on the constructor object (same JS-shim trick as
`QCryptographicHash.hash`, V4 quirk #21).

**3. Secure random.** `secrets.token_bytes`, `random.randint`,
`crypto.randomBytes`. V4 has `Math.random` only (not crypto-grade, no bytes).
`QRandomGenerator` as a static-utility QObject: `global()`/`securelySeeded()`,
`bounded(lo,hi)`, `generateUint64()`, and a `randomBytes(n)` returning an
`ArrayBuffer` (auto-converts from `QByteArray`).

**4. Glob / directory walk.** `glob.glob`, `os.walk`, recursive `readdir`. `QDir`
+ `nameFilters` covers single-level; `QDirIterator` (with
`QDirIterator::Subdirectories`) covers recursive walk and is the missing piece.
Wrap as a QObject that takes (path, filters, recursive flag) and returns a JS
array of paths — avoid exposing the stateful C++ iterator across the V4 boundary;
materialize eagerly. *Risk:* very large trees — document that it returns a full
array, not a generator.

**5. base64 / hex / compress.** `base64`, hex dumps, `zlib`. JS `atob`/`btoa` are
string-only and absent/unreliable in V4; binary needs `QByteArray::toBase64`,
`fromBase64`, `toHex`, `fromHex`, plus `qCompress`/`qUncompress`. Expose as a
static helper singleton (e.g. `QByteArrayUtil` or fold onto a `Buffer`-ish
object). **Note:** `qCompress` uses Qt's own length-prefixed zlib framing — it is
**not** gzip/`zlib`-stream compatible across tools; document this clearly so
scripts don't expect interop.

**6. DNS + interfaces.** `socket.gethostbyname`, `os.networkInterfaces`.
`QHostInfo::lookupHost` (async — wire to `EventTracker` and return a Promise, like
the NAM binding) plus `QHostInfo::fromName` (sync). `QNetworkInterface::allInterfaces`
enumerates addresses/MACs/flags — a static-utility QObject returning plain JS
objects. High value for any network-config script.

**7. which / executable lookup.** `shutil.which`. One line:
`QStandardPaths::findExecutable` — add a `Q_INVOKABLE` forwarder to the existing
`js-standard-paths.*` wrapper. Cheapest win on the board.

---

## Tier 2 — medium value, good mapping

| # | Replaces | Qt class | Kind | Effort | Status |
|---|---|---|---|---|---|
| 8 | `shutil.copy`/`move`/`rmtree` (high-level) | `QFile::copy`/`rename` + recursive `QDir` | extend `Fs` singleton | S | **DONE** |
| 9 | `locale` (number/date formatting) | `QLocale` | value-type (member) | M | **DONE** |
| 10 | `mimetypes` | `QMimeDatabase` | `Mime` singleton | S | **DONE** |
| 11 | `xml.etree`, streaming parse | `QXmlStreamReader`/`QXmlStreamWriter` | QObject subclass | L | **DONE** |
| 12 | `time.monotonic`, perf timing | `QElapsedTimer` | value-type (member) | S | **DONE** |
| 13 | `struct`, `Buffer` typed pack | `QDataStream` (over `QByteArray`) | QObject wrapper | M | **DONE** |
| 14 | `ssl`/`tls` raw socket | `QSslSocket` | QObject subclass (mirror `js-tcp-socket`) | L | **DONE** |

### Detail

**8. High-level fs ops.** `QFile::copy`/`rename`/`remove` exist on the base but a
recursive copy-tree / remove-tree convenience is missing. Extend `js-dir.*`
(`removeRecursively()` already exists on `QDir`; expose it) and add a copy-tree
helper. Keeps the common `shutil` ergonomics without scripts hand-rolling
recursion.

**9. Locale.** `QLocale` for locale-aware number/date/currency formatting and
parsing — relevant once scripts emit human-facing output. Value type → member
wrapper.

**10. MIME types.** `QMimeDatabase::mimeTypeForFile`/`ForData` — useful when a
script serves files or branches on content type. Static-utility QObject, trivial.

**11. XML streaming.** `QXmlStreamReader`/`Writer` for config and data interchange
where JSON isn't the format. Larger (pull-parser state machine across the V4
boundary) — defer unless a concrete need appears.

**12. Monotonic clock.** `QElapsedTimer` for benchmarking / timeouts independent of
wall clock. Small value-type wrapper; pairs naturally with the timer globals.

**13. Binary pack/unpack.** `struct`/`Buffer` typed reads. `ArrayBuffer`↔`QByteArray`
already auto-converts; `QDataStream` adds typed, endian-aware
`readInt32`/`writeDouble`/etc. Wrap over a `QByteArray`. *Risk:* `QDataStream`'s
default serialization format is Qt-specific — expose the primitive typed ops, not
`operator<<` on Qt containers.

**14. TLS sockets.** `QSslSocket` for raw TLS client/server (HTTPS *client* is
already covered by NAM). Mirror the `js-tcp-socket.*` async + `EventTracker`
pattern; larger because of the cert/error surface. Lower priority than Tier 1.

---

## Tier 3 — high embedded value, **requires a new Qt module dependency**

These need `find_package(Qt6 ...)` + `target_link_libraries` additions in
`lib/qt-bindings/CMakeLists.txt` (and the Buildroot package). Flagged for an
explicit go/no-go because they expand the footprint guarantee.

| # | Replaces | Qt class (module) | Notes |
|---|---|---|---|
| 15 | `pyserial` | `QSerialPort` / `QSerialPortInfo` (**Qt SerialPort**) | **DONE** — ships in the dlopen'd `Qore.Serial` plugin (`lib/qt-bindings/serial/`, `require('qore:serial')` / `import Qore.Serial`); the original "strong recommend" rationale stood up — UART/RS-232/RS-485 is the daily reason to script an RPi. Async → `EventTracker`; one wrapper pair + info enumerator. |
| 16 | `http.server`, Node `http` server | `QHttpServer` (**Qt HttpServer**, 6.4+) | **DONE** — ships in the dlopen'd `Qore.HttpServer` plugin (`lib/qt-bindings/httpserver/`, `require('qore:httpserver')` / `import Qore.HttpServer`). `JsHttpServer` (composition — `QHttpServer` is `final`) wraps `get`/`post`/`put`/`del`/`patch`/`head`/`options`/`route(method,path,fn)`; sync handlers only (handler runs on the server's owner thread = engine thread); Qt 6.8 has no `QHttpServer::listen()` so it binds a `QTcpServer`. Pairs with the NAM client for round-trip tests (`tests/test-http-server.js`). |
| 17 | Modbus / CAN field buses | `QModbusClient` / `QCanBus` (**Qt SerialBus**) | Industrial/automation embedded. Lower frequency than serial; list as opt-in. |

---

## Out of scope (no clean Qt mapping)

- `tarfile` / `zipfile` — Qt Core has no archive support (KArchive is KDE, not a
  dependency we take). Shell out to `tar`/`unzip` via `QProcess` instead.
- `smtplib` / `email`, `ftplib` — no Qt Core equivalent.
- GPIO / I2C / SPI (`RPi.GPIO`, `gpiozero`, `smbus`) — no Qt class. **But**
  sysfs/chardev access is already possible today via the existing `QFile`
  binding (`/sys/class/gpio/...`, `/dev/i2c-*`); document the pattern rather than
  add a binding.
- Pure-JS-replaceable utilities (see Method) — `json`, `math`, `collections`,
  `itertools`, `functools`, `argparse`, `csv`, `textwrap`.

---

## Suggested build order

1. ~~**#1 environment/process**, **#7 which**, **#2 uuid**, **#3 random**,
   **#5 base64/hex**~~ — DONE (2026-06; see "Landed" above).
2. ~~**#4 glob/walk**~~ (DONE 2026-06; `Fs` singleton), ~~**#6 DNS/interfaces**~~
   (DONE 2026-06; `QHostInfo` + `QNetworkInterface` JS globals) — Tier-1 complete.
3. ~~**#15 QSerialPort**~~ — DONE (2026-06). Landed as the **`Qore.Serial`** plugin
   (`lib/qt-bindings/serial/`), the first binding authored in the modular `Qore.*`
   shape (see `plans/done/013-qt-bindings-modular.md`): one `.so`, two doors — declarative
   `SerialPort` / `SerialPortInfo` (`QML_NAMED_ELEMENT`, host-portable: runs under
   bare `qoreml`) and a `qorejs_register_module` entrypoint reached by
   `require('qore:serial')`. `QSerialPort` wrapper (mirrored Baud/DataBits/Parity/
   StopBits/FlowControl/Error enums, tracker-retain while open) + `QSerialPortInfo`
   singleton (`availablePorts`/`availablePortNames`). Tests: `tests/test-serial-port.js`
   (socat PTY loopback, gated by `// requires: serial`); example `examples/serial-loopback.js`.
   This pass also landed the **modular loader scaffolding** the rest of the split
   needs: the shared `libqore-core.so` plugin contract (event-tracker + the
   `qt-bindings-base` helpers, now absorbed into it) and the `qore:<name>`
   require scheme (`lib/qore-runtime/native-bindings.{h,cpp}`).
   The Network/Sql/DBus migration deferred here has since LANDED
   (`plans/done/013-qt-bindings-modular.md`): those bindings are now the
   `Qore.Network`/`Qore.Sql`/`Qore.DBus` plugins and the binary links only
   Core+Qml.
4. ~~**#8** high-level fs, **#10** MIME, **#12** monotonic clock~~ — DONE
   (2026-06; see "Landed" above).
5. **#9 locale, #11 XML, #13 pack/unpack, #14 TLS** — DONE (2026-07; see
   "Landed" table). **Tier-2 is now complete.**

**Cross-reference:** the modular split (`plans/done/013-qt-bindings-modular.md`)
LANDED — author each new binding directly into its target plugin (#14 TLS and
#16 `QHttpServer` → `Qore.Network`; #17 SerialBus → a new `Qore.SerialBus`;
QtCore-only entries #9/#11/#13 → eager globals or the `lib/qore-qml`
singletons), so new optional-Qt-module surface ships as optional `.so`s from
day one.

QtCore entries land their registration in `lib/qt-bindings/register-all.cpp`
(the source of truth for the eager Core+Qml globals — NOT for plugin surface,
which self-registers in its `*-entrypoint.cpp`) and follow the wrapper
patterns in CLAUDE.md. Existing
exemplars to copy: `js-standard-paths.*` (static-utility + `copyEnumsToJsValue`),
`js-cryptographic-hash.*` (static JS shims), `js-file-info.*`/`js-url.*`
(value-type-as-member), `js-tcp-socket.*` (async + `EventTracker`).

---

## Addendum — host portability: expose as `Qore` types first, JS-global second

This roadmap implicitly assumed the **JS-global** exposure path
(`engine.globalObject().setProperty("QUuid", …)` in `register-all.cpp`). That
path only exists when the **qorejs host** runs its startup registration. It is
invisible to any other QML host — stock QtQuick `qml`, `qmlscene`, even our own
`qoreml` — because those never call qorejs's registration code.

There are two distinct name-resolution mechanisms, and they do not overlap:

| Reach a binding via… | Resolves through | Available in |
|---|---|---|
| `import Qore` → `Process {}`, `Sys.foo()` | QML document import → declarative type / `QML_SINGLETON` | **any** QML host on the import path (`import` is QML-only syntax) |
| bare global `QUuid` / `process` | engine global object (host-injected) | qorejs `.js` **and** qorejs-hosted QML only — **not** stock QtQuick/`qoreml` |
| `require('qore:…')` | CommonJS loader | qorejs `.js` only |

This gap is now MOSTLY CLOSED: the `lib/qore-qml` singletons
(`Sys`/`Crypto`/`Bytes`/`Fs`/`Mime`) and the `Qore.*` plugins are declarative
`qt_add_qml_module`s that load in any host, like `Tui`. Only the QtCore
async-lifecycle pair (`Process`, `FileSystemWatcher`) remains imperatively
registered by qorejs (`register-qml-bindings.cpp`) — they retain qore-core's
`EventTracker`, so they're effectively qorejs-only.

**Authoring rule for every new binding below — host-portable form:**

1. **Declarative first.** Author the wrapper into a real `qt_add_qml_module`
   `Qore` plugin (promote `Qore` off imperative `qmlRegisterType`, matching
   `Tui`). Async-lifecycle classes → `QML_NAMED_ELEMENT` (`Process`,
   `SerialPort`, …); stateless utilities (#1 process/env, #2 uuid, #3 random,
   #5 base64/hex, #7 which) → `QML_SINGLETON` namespace objects
   (`Sys`, `Crypto`, …), reachable by bare name after `import Qore`.
2. **JS global is an alias, not a second registration.** qorejs's
   `register-all.cpp` should inject *the same backing object* under *the same
   name* into the engine global — `globalObject().setProperty("Sys", <same
   singleton>)` — instead of a separate `newQMetaObject`/`newQObject`. One
   implementation, two seams onto it.
3. **Result: portable snippet bodies.** Code that only touches singleton
   namespaces present in both worlds (`Sys.readFile(p)`, `Crypto.randomUUID()`)
   runs identically in a `.js` script and a `.qml` document. The per-host glue —
   the `import Qore` line in QML vs. qorejs's injection for `.js` — stays
   *outside* the shared snippet. ("The import is the seam," per
   `plans/009-tui-remote.md`.)

**Keep out of any cross-host snippet** (no portable form): `import`/`require`,
the qorejs `exit()` global (use `Qt.exit(code)`), `argv`/`__filename`/
`setTimeout`/`signalToPromise`, and `async`/`await` (V4 quirk #2). If a snippet
needs a qorejs-only global, pass it in as a parameter rather than referencing it
free.

This dovetailed with `plans/done/013-qt-bindings-modular.md` as hoped: the
host-portable exposure and the modular split landed as one refactor — the
`Qore.*` plugins are declarative modules AND `require('qore:<name>')` targets.
