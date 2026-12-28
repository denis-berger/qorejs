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
3. **Optional plugin modules** — `Qore.Network` / `Sql` / `DBus` / `Serial` /
   `HttpServer` / `JLink` / `Bluetooth`,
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
| `Crypto.randomBytes(n)` | `n` bytes of the operating system's random numbers, good for keys and tokens → `ArrayBuffer` |
| `Crypto.randomInt(hi)` / `Crypto.randomInt(lo, hi)` | uniform int in `[lo, hi)`, bounds up to 2^53 |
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
| `Fs.list(dir[, filters])` | entry **names** (one level), of every kind: devices, pipes and links to nowhere too |
| `Fs.walk(dir[, filters])` | recursive **paths** of all that is no directory, sorted. Do not open them all: a pipe waits for its other end |
| `Fs.glob(pattern)` | matched **paths** (`Fs.glob("/dev/ttyUSB*")`); patterns are case-sensitive |
| `Fs.copy(src, dst)` / `Fs.move(src, dst)` | single file (move works on dirs too) |
| `Fs.remove(path)` / `Fs.removeTree(dir)` | file / recursive dir. `removeTree` refuses an empty path, a file and a link to a directory |
| `Fs.copyTree(src, dst)` | recursive copy; links stay links, new directories get the permissions of the old ones. `false` for a copy into itself, and when something (a pipe, a file that is there already) was not copied |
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

> Return caveat: methods returning `QStringList` (e.g. `Fs.walk`) are **not**
> `Array.isArray`, but they carry the full `Array.prototype` API (`.map`,
> `.filter`, `.join`, `.forEach`, …) — iterate directly. See
> [Binary data](10-binary-data.md).

## qorejs-only async types

These are the QML forms of `QProcess` and `QFileSystemWatcher`, on the bare
`Qore` URI, qorejs-only (not in `qoreml`). They are started by a call, as in JS:
what to run or watch is no property.

| QML element | Wraps | Use |
|-------------|-------|-----|
| `Process` | `QProcess` | `Process { id: p; onFinished: …; Component.onCompleted: p.start("ls", ["-l"]) }` |
| `FileSystemWatcher` | `QFileSystemWatcher` | `FileSystemWatcher { id: w; onFileChanged: …; Component.onCompleted: w.addPath("…") }` |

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
| `QSslSocket` (raw TLS client) | `SslSocket` |

`QNetworkReply` is enum-access only (instances come from a `NetworkAccessManager`).

A port outside 0–65535 throws a `RangeError`, in every `listen`, `bind`, `connect`
and `writeDatagram` of this module and of `Qore.HttpServer`.

A socket or server keeps the script running while it listens, connects or is
connected. That includes a connection a `QTcpServer` accepted, once you have taken it
with `nextPendingConnection()`: it lives on when its server closes. Connections
nobody took go with the server.

A `QUdpSocket` listens on all interfaces with `bind(port)` and on one with
`bind(address, port)`; both take a mode such as `QUdpSocket.ShareAddress` as last argument.
It reads with `receiveDatagram()`, which returns `{ data, senderAddress,
senderPort, destinationAddress, destinationPort }`, or `null` when nothing waits:

```js
sock.readyRead.connect(() => {
    for (let d; (d = sock.receiveDatagram()); )
        sock.writeDatagram("got " + d.data.toString(), d.senderAddress, d.senderPort)
})
```

`QSslSocket` is a raw TLS client (below the NAM/HTTP layer): `connectToHostEncrypted(host, port)`,
`waitForEncrypted()`, `isEncrypted()`, `setProtocol()` / `setPeerVerifyMode()`,
`ignoreSslErrors()`, `sslErrorsList()`, `peerCertificate()` → info map, plus
file-based PEM loaders (`setLocalCertificateFromFile` / `setPrivateKeyFromFile`; the
certificate file may hold a chain, own certificate first).
Same tracker lifecycle as `QTcpSocket`.

#### HTTP walkthrough

A `QNetworkAccessManager` (NAM) issues requests; each returns a `QNetworkReply`
you wire signals to. The reply is **async** — connect `finished` / `errorOccurred`
rather than blocking. Because a `QNetworkReply*` only surfaces slots and
`Q_PROPERTY` to V4 (quirk #16), the reply is a thin re-exposed wrapper: read the
body with `readAll()`, the HTTP status with `statusCode()`, and a response
header with `rawHeader(name)` (text; `hasRawHeader(name)` tells whether it was sent).

```js
const { QNetworkAccessManager, QNetworkRequest } = require("qore:network")

const nam = new QNetworkAccessManager()
const req = new QNetworkRequest("https://example.com/api")
req.setHeader(QNetworkRequest.UserAgentHeader, "qorejs")

const reply = nam.get(req)                    // .get / .post / .put / .deleteResource
reply.errorOccurred.connect(function () {
    console.error("HTTP error:", reply.errorString())
    exit(1)
})
reply.finished.connect(function () {          // fires on success AND after error
    console.log("status:", reply.statusCode())
    console.log(reply.readAll().toString())   // body: ArrayBuffer → UTF-8
    exit(0)
})
// belt-and-braces: a NAM can hang on a dead host — cap it
setTimeout(function () { console.error("timeout"); exit(1) }, 15000)
```

A **POST** adds a body (and usually a content-type header):

```js
req.setHeader(QNetworkRequest.ContentTypeHeader, "application/json")
const reply = nam.post(req, JSON.stringify({ hi: "there" }))
```

Notes: the NAM keeps the loop alive while a request is in flight, so you don't
need to hold a reference to keep the script running. A finished reply belongs to the
script: keep the reference as long as you need it, and its body is freed with it. Both
`errorOccurred` and `finished` fire on failure; guard with `reply.error()` if you
share one handler. See `examples/http-get.js`.

### `Qore.Sql`

| JS (`require('qore:sql')`) | QML (`import Qore.Sql`) |
|-----------------------------|-------------------------|
| `QSqlDatabase` (statics `addDatabase(driver)`, `drivers()`, `isDriverAvailable(name)`) | `SqlDatabase` |
| `QSqlQuery` (`prepare`, `exec`, `next`, `value`, …) | — (made in JS: `new QSqlQuery(db)`) |

```js
const { QSqlDatabase, QSqlQuery } = require("qore:sql")
const db = new QSqlDatabase("QSQLITE")
db.setDatabaseName(":memory:")
if (!db.open()) { console.error(db.lastError().text); exit(1) }

const q = new QSqlQuery(db)
q.exec("CREATE TABLE people (id INTEGER PRIMARY KEY, name TEXT, age INTEGER)")
q.prepare("INSERT INTO people (name, age) VALUES (:n, :a)")
q.bindValue(":n", "alice"); q.bindValue(":a", 30); q.exec()

q.exec("SELECT name, age FROM people ORDER BY name")
while (q.next()) console.log(q.value(0), q.value(1))
```

`bindValue(placeholder, value)` takes the index or the name, with or without the
colon, and throws for one the statement does not have. A value is `null`, a boolean,
a number, a string, a `Date` or bytes; an array, an object or a function throws a
`TypeError` (store `JSON.stringify(v)`). `addBindValue([…])` with one value per row
is for `execBatch()`.

A `SELECT` that is not read to its end keeps its lock until the query is collected:
call `q.finish()` when you stop early. A second database under the name of an earlier
one takes the connection over, and the earlier one is closed.

#### SQLite gotchas

The QSQLITE driver has sharp edges worth knowing before they surprise a script:

- **DATETIME columns come back as strings, not `QDateTime`.** Wrap with
  `new Date(str)`, or store epoch integers and read them as numbers.
- **Duplicate column names collapse.** `q.record()` keyed by name keeps only the
  **last** column of a given name — alias them in the SELECT (`a.id AS a_id`).
- **`q.size()` is `-1` for SELECTs.** SQLite doesn't report a forward-only row
  count; iterate with `next()`. For writes use `numRowsAffected()`.
- **`lastInsertId()` truncates silently above 2⁵³** (JS number precision) — use a
  TEXT or explicit key if you mint ids past that.
- **`close()` calls `removeDatabase()` — irreversible.** The connection can't be
  reopened; construct a fresh `QSqlDatabase` instead.

For CPU-bound or long-running queries, run the database on a
[`Worker`](07-async.md#worker) so it doesn't block the loop — see
`examples/sqlite-worker.js` (and note quirk #31: a handler-worker must be
`terminate()`d).

### `Qore.DBus`

| JS (`require('qore:dbus')`) | QML (`import Qore.DBus`) |
|-----------------------------|-------------------------|
| `QDBusInterface` (call methods on a bus service) | `DBusInterface` (uncreatable — construct from JS) |
| `QDBusVariant` (a value with its D-Bus type) | `DBusVariant` (`new DBusVariant(value, type)`) |
| `DBusConnection` (service-side object export) | `DBusConnection` / `DBusObject` / `DBusMethod` |

#### Typed calls

`call(method, args)` sends each JS value as its natural type (a whole number
as `i`, other numbers as `d`, an array as `av`, an object as `a{sv}`, an
`ArrayBuffer` as `ay`). `null`, `undefined` and functions have no D-Bus form and
throw a `TypeError`, at any depth. A method declared with other
types (`uint16`, byte arrays, dicts) refuses that. Pass the D-Bus signature as
the last argument and the values are encoded to it:

```js
const { QDBusInterface } = require('qore:dbus');
const avahi = new QDBusInterface("org.freedesktop.Avahi", groupPath,
                                 "org.freedesktop.Avahi.EntryGroup", "system");
avahi.call("AddService",
           [-1, -1, 0, "my device", "_http._tcp", "", "", 8080, ["path=/"]],
           "iiussssqaay");
iface.callAsync("Method", [{ key: "value" }], (reply, err, errName) => {}, "a{sv}");
```

Every scalar type is supported. Containers: an array `a<T>` from a JS array
(`ay` also from an `ArrayBuffer`, a typed array or a string, sent as UTF-8), a dict `a{KV}`
from a JS object (a key of a numeric type is read as a number, `"0xffff"` too,
one of type `b` is `"true"` or `"false"`) and a struct
`(...)` from a JS array of its members. An array or dict whose element type Qt
has no metatype for (an array of structs) is refused. A value that does not fit its type (`70000` for `q`, a text with a
NUL character), a wrong argument count or a malformed signature throws a
`TypeError`.

Replies decode the other way: arrays to JS arrays, dicts to objects, structs
to arrays, a byte array (`ay`) to an `ArrayBuffer`. A method that returns nothing
gives `[]`.

#### Values inside a variant

A variant (`v`, also each value of an `a{sv}`) carries its own type, and many
services look at it. Without help a value has its natural type in there, with a
signature and without: a whole number in the range of an `i` is `i`, any other
`d`, an array `av`, an object `a{sv}`. `QDBusVariant` names another one:

```js
const { QDBusInterface, QDBusVariant } = require('qore:dbus');
const service = new QDBusInterface("org.freedesktop.Notifications", "/org/freedesktop/Notifications",
                                   "org.freedesktop.Notifications");
service.call("Notify", ["backup", 0, "", "Disk full", "", [], {
    urgency: new QDBusVariant(2, "y"),                                 // a byte
    "image-data": new QDBusVariant([w, h, w * 4, true, 8, 4, pixels], "(iiibiiay)")
}, -1], "susssasa{sv}i");
```

The type is one complete D-Bus type. This works wherever a variant is written: in
calls, in what an exported method returns, in properties, at any depth. As an
argument of its own, without a signature, it is sent as `v`; where the signature
asks for something else than `v` it is refused. `variant()` and `signature()` give
back what it was made of. It is checked when it is sent, so a wrong value throws
there, and the message says where it was: `argument 6 ('a{sv}'): key 'urgency':
300 is not an integral value in [0, 255] for D-Bus type 'y'`.

A variant that arrives is its plain value, the type is not kept.
In QML: `import Qore.DBus`, then `new DBusVariant(2, "y")`.

#### Errors, subscriptions, buses

- A failed `call()` returns `undefined`: `lastError()` has the text,
  `lastErrorName()` the D-Bus name (`org.freedesktop.DBus.Error.ServiceUnknown`).
  `callAsync()` passes both to its callback, and both are empty on success. An
  error that comes without a text has its name for the text.
- `iface.setTimeout(ms)` limits the later calls of that object, `call()` and
  `callAsync()`: without an answer by then they fail with
  `org.freedesktop.DBus.Error.NoReply`. -1 (the default) is D-Bus's own 25 s, and
  2147483647 waits for ever. A `call()` stops everything while it waits, timers and the
  screen too. The service is not told that nobody waits any more: it may still do what it
  was asked for. For two limits make two objects.
- `iface.setInteractiveAuthorizationAllowed(true)`: the service may ask the user for a
  password first (polkit), instead of refusing. Give such calls a long timeout.
- `iface.subscribe(signal, cb)` calls `cb(args, path, message)`, with who sent it in
  [`message.service()`](#who-is-asking); `iface.unsubscribe(signal)`
  ends every subscription of that object to the signal.
- An object with a call in flight or a subscription is not garbage-collected. A
  call in flight keeps the process too; a subscription does not. A script that only
  listens needs something else to stay for, or an `exit()` of its own.
- What a callback throws is printed as a warning, the script goes on.
- A bus is `"session"` (default) or `"system"`. With any other name nothing is
  connected: `isValid()` / `isConnected()` are false and `lastError()` says why.

#### Service-side export

`DBusConnection` exports JS-callable methods on the bus (any peer — e.g. a
BlueZ `AgentManager1` pairing agent — can then call them). Two faces, same
engine underneath:

```js
const { DBusConnection } = require('qore:dbus');
const bus = new DBusConnection('system');            // 'session' (default) | 'system'
const obj = bus.exportObject('/dendrite/agent', {
    interface: 'org.bluez.Agent1',
    methods: {
        Release:        { call() { /* unlock */ } },
        RequestPasskey: { in: 'o', out: 'u', call(dev) { return '123456'; } },
        Cancel:         { call() {} }
    }
});
obj.path;            // '/dendrite/agent'
obj.unregister();    // idempotent
bus.registerService('org.example.Foo');   // optional well-known name
```

```qml
DBusConnection {
    bus: "system"
    DBusObject {
        path: "/dendrite/agent"
        interfaceName: "org.bluez.Agent1"
        DBusMethod {
            name: "RequestPasskey"
            inSignature: "o"
            outSignature: "u"
            call: function(dev) { return passkey.text }   // bindable to UI state
        }
    }
}
```

Rules and limits:

- `in`/`out` are D-Bus signature strings — **one complete type per
  argument/return value**, containers included (`in: "aya{sv}"`, `out:
  "ay"`), encoded like typed calls; unix fds (`h`) and malformed signatures
  are rejected at export time. Container arguments arrive decoded (an
  `a{sv}` as an object, `ay` as an ArrayBuffer). With more than one `out`
  type the JS function returns an array.
- A call whose arguments are not of the `in` types is answered with
  `org.freedesktop.DBus.Error.InvalidArgs`, and the function does not run.
- Integer out-codes are never rounded: a JS `1.5` for `u` is an
  `InvalidArgs` error reply, not `2`. `x`/`t` values above 2^53 lose
  precision in JS (V4 has no 64-bit integer type).
- Error replies: return or throw `{ __dbusError: 'org.bluez.Error.Rejected',
  message: '...' }` in the JS function. Anything else it throws becomes
  `io.qorejs.Error.JsError` with the exception text, and so does an error name
  D-Bus does not allow (it needs a dot).
- **Delayed replies** — `async: true` on a method (JS descriptor only): the
  function gets a reply handle as its LAST argument and answers whenever it
  likes; its return value is ignored. `reply.resolve(value)` encodes like a
  synchronous return (a `{ __dbusError }` object included),
  `reply.reject(name, message)` sends a named error; the first answer wins,
  `reply.answered` tells. A synchronous throw still error-replies. A handle
  dropped unanswered replies `io.qorejs.Error.NoReply` when GC collects it —
  keep it until you answer. A caller in the SAME process (a `QDBusInterface`
  on the exported object) only gets answers given before the function
  returns — Qt's in-process loop refuses delayed replies ("local-loop
  message cannot have delayed replies"). A Promise works through JS:
  `p.then(function (v) { reply.resolve(v); }, function (e) { reply.reject("org.bluez.Error.Failed", String(e)); })`.

  ```js
  RequestPasskey: { in: 'o', out: 'u', async: true,
                    call(dev, reply) { askUser(dev).then(function (pk) { reply.resolve(pk); }); } }
  ```
- The connection is the SHARED Qt bus handle (`QDBusConnection::sessionBus()`/
  `systemBus()`): two `DBusConnection` instances for the same bus are the
  same connection, and a well-known name can only be registered once.
- While any object is exported the process stays alive (tracker-retained,
  like a listening `HttpServer`); unregister everything (or `exit()`) to let
  it quit.
- Main-thread only (the qorejs model — per-thread tracker and engine).

Properties (JS descriptor only): `properties: { Name: { type, get | value,
set? } }` serves `org.freedesktop.DBus.Properties` (`Get` / `GetAll`) and
lists them in `Introspect`. `type` is ONE complete D-Bus type, containers
included (`as`, `a{qv}`, `a{sv}` — as typed calls encode them); `value` is a
constant (checked at export), `get()` is called on every read; `set(v)`
makes the property `readwrite` (without it `Set` replies `PropertyReadOnly`)
and refuses a value like a method does. A written value has to be of the
property's type (`InvalidArgs` otherwise); among the number types the value has
to fit.
`obj.propertiesChanged(
[names])` emits `PropertiesChanged` with the current values (all when no
names) — how a peer (BlueZ) is told to re-read. A descriptor needs at least one of
`methods`, `properties` and `signals`.

```js
const adv = bus.exportObject('/io/example/adv0', {
    interface: 'org.bluez.LEAdvertisement1',
    properties: {
        Type:             { type: 's', value: 'broadcast' },
        ManufacturerData: { type: 'a{qv}', get() { return { 0xffff: payload }; } },
        TxPower:          { type: 'n', get() { return tx; }, set(v) { tx = v; } }
    },
    methods: { Release: { call() {} } }
});
adv.propertiesChanged(['ManufacturerData']);
```

(`lib/bluez-advertisement.js` wraps exactly this — see Bluetooth below.)

##### Signals of its own

`signals: { Name: "signature" }` declares what an object may send, `""` for a signal
without arguments. `Introspect` lists them. `obj.emitSignal(name, args)` sends one to
everybody who listens, at the path and with the interface of the object:

```js
const sensor = bus.exportObject("/io/example/sensor", {
    interface: "io.example.Sensor",
    signals: { Alarm: "su", Cleared: "" }
});
sensor.emitSignal("Alarm", ["too hot", 90]);
sensor.emitSignal("Cleared");
```

`args` is an array as in `call()`, encoded like a typed call. A name that is not
declared and a value that does not fit throw a `TypeError`. After `unregister()`
nothing is sent. `DBusObject` in QML has no signals; there, call `exportObject()` of the
`DBusConnection`, which takes the same descriptor.

##### Who is asking

`obj.message()` is the call that a function of the object is running for, as
`QDBusContext::message()` in Qt: in a method, in a `set`, and in a `get` that a peer
asked for. Outside of that it is `null`, so an `async` method takes it before it
returns, and may keep it. It has `service()`, `path()`, `interface()`, `member()` and
`signature()`. In QML it is `message()` of the `DBusObject`.

`service()` is the unique name of the caller (`":1.42"`). The bus gives it out, no
program can pretend to be another one. The bus also knows whose process it is, and may
be asked while the method runs:

```js
const dbus = new QDBusInterface("org.freedesktop.DBus", "/org/freedesktop/DBus",
                                "org.freedesktop.DBus", "system");
const obj = bus.exportObject("/io/example/power", {
    interface: "io.example.Power",
    methods: { Off: { call() {
        const uid = dbus.call("GetConnectionUnixUser", [obj.message().service()], "s");
        if (!uid || uid[0] !== 0)
            throw { __dbusError: "org.freedesktop.DBus.Error.AccessDenied", message: "root only" };
        powerOff();
    } } }
});
```

On the system bus a peer needs a rule in `/etc/dbus-1/system.d` anyway to reach a
service; that is the place for a rule that is the same for all methods.

To notice that a client has gone, compare its name in `NameOwnerChanged`:

```js
bus.subscribe("org.freedesktop.DBus", "", "org.freedesktop.DBus", "NameOwnerChanged",
              function (args) { if (args[0] === client && args[2] === "") release(client); });
```

ObjectManager: `exportObject(root, { objectManager: true })` answers
`org.freedesktop.DBus.ObjectManager.GetManagedObjects` with every object
exported on that bus (by any `DBusConnection` of the thread) strictly below
`root`, each as `{ interface:
{ its properties, typed } }` — the tree BlueZ reads from a GATT application.
`interface` may be omitted for such a root. `InterfacesAdded`/`Removed` are
not emitted: export the whole tree before handing the root to a peer.

Signal subscriptions with wildcards — `bus.subscribe(service, path,
interface, member, cb)`: an empty `service` or `path` matches any sender /
object; `cb(args, path, message)` gets the decoded arguments, the emitting
object's path and the [message](#who-is-asking). Returns a handle with `unsubscribe()`.

```js
bus.subscribe("org.bluez", "", "org.freedesktop.DBus.Properties", "PropertiesChanged",
              function (args, path) { /* args = [iface, changed, invalidated] */ });
```


### `Qore.Serial`

| JS (`require('qore:serial')`) | QML (`import Qore.Serial`) |
|--------------------------------|---------------------------|
| `QSerialPort` (baud/parity/stop bits, `QSerialPort.*` enum values; `canReadLine()` / `readLine()`; `waitForReadyRead(ms)` to read without the event loop; `errorOccurred(ResourceError)` and a closed port when the device goes away) | `SerialPort` |
| `QSerialPortInfo` (singleton: `availablePorts()`, `availablePortNames()`) | `SerialPortInfo` |

### `Qore.HttpServer`

An HTTP endpoint (`QHttpServer`). Register route handlers per method, then
`listen`.

| JS (`require('qore:httpserver')`) | QML (`import Qore.HttpServer`) |
|-----------------------------------|-------------------------------|
| `HttpServer` (`get`/`post`/`put`/`del`/`patch`/`head`/`options`/`route`, `stream`, `ws`, `serveStatic`, `setWebSocketAuth`, `listen`/`listenTls`/`close`/`isListening`/`serverPort`, `setMaximumBodySize`/`setMaxAllowedIncomingMessageSize`/`setMaximumBacklog`), `WebSocket` (client) | `HttpServer`, `WebSocket` |

```js
const { HttpServer } = require("qore:httpserver")
const server = new HttpServer()

server.get("/hello", (req) => "hi")                 // string  -> 200 text/plain
server.get("/api",   (req) => ({ ok: true }))       // object  -> 200 application/json
server.post("/echo", (req) => ({                    // descriptor -> explicit
    status: 201, body: "got: " + req.body.toString(), type: "text/plain",
    headers: { "X-Note": "hi" },
}))

const port = server.listen("127.0.0.1", 0)          // 0 -> ephemeral; returns the port
```

**The handler** is called `handler(req, ...captures)`. `req` carries `method`,
`path`, `url`, `query` (object), `headers` (object), `body` (an `ArrayBuffer` —
`.toString()` for UTF-8), `params` (captured path segments, below), and
`remoteAddress` (the peer's IP; an IPv4-mapped IPv6 address comes back as
plain IPv4).

**Return-value contract** (also applies to a resolved Promise / streamed value):

| return | response |
|--------|----------|
| string | 200 `text/plain` |
| plain object, array | 200 `application/json` (as `JSON.stringify` writes it) |
| `ArrayBuffer`, typed array | 200 `application/octet-stream` |
| `{ status, body, type, headers }` | explicit (any key present ⇒ descriptor); an object or array as `body` is sent as JSON |
| `undefined` / `null` | 204 No Content |
| `Promise<any-of-the-above>` | async (below) |

**Async handlers.** Return a Promise and the connection stays open until it
settles — await a DB query, an outbound fetch, a timer. A rejected Promise (or a
handler that throws, whatever it throws) becomes 500 (never silent — quirk #17), and
so does a value without a JSON form, such as a circular object. End `.then` chains
with a terminal value; don't leave a throw unhandled.

A HEAD request gets the headers of the answer without its body, whichever route
answers it. For a body you do not want to build, return a descriptor with a
`Content-Length` header.

```js
server.get("/slow", (req) => new Promise((resolve) => {
    setTimeout(() => resolve({ status: 202, body: "later" }), 50)
}))
```

**Path captures.** `<arg>` placeholders in the path arrive as extra handler
arguments *and* on `req.params` (positional, strings — V4 has no integer type,
quirk #11). Up to 8 captures.

```js
server.get("/users/<arg>",        (req, id)   => ({ id }))
server.get("/a/<arg>/b/<arg>",    (req, x, y) => `${x}-${y}`)   // also req.params[0/1]
```

**Static files.** `serveStatic(dir, urlPrefix = "/")` serves files under `dir`
for any request path at or below `urlPrefix` that no explicit route claimed
(explicit routes always win — it's a fallback). Auto-mime; a directory request
serves `index.html`; a path or symlink that leads outside `dir` is a 404 like any
missing file. Only GET and HEAD are served, anything else is a 405. Files are sent
from disk as the client takes them, not read into memory first. Mounts stack.
A third argument names a single-page-app fallback. A browser navigating to a
path under the prefix that has no file (the request accepts `text/html`) gets
that file instead of a 404. This serves a deep link into a client-routed
app. A missing script or stylesheet still gets a 404.

The fallback can also be a function. It answers those navigations like a
route handler (`handler(req)`, same return contract, sync or Promise), so the
page can be built per request. `qorejs --serve-web` renders its document this
way.

Every static answer carries an `ETag` (mtime+size), `Last-Modified` and
`Cache-Control: no-cache`, and a matching `If-None-Match` is answered with a
bodyless `304` — a reload revalidates instead of refetching the whole asset
(an edit changes the ETag, so a stale file is never served).

**Precompressed files.** A sibling `<file>.gz` is sent instead of `<file>` to
a client whose `Accept-Encoding` admits gzip (every browser), with
`Content-Encoding: gzip`, the plain file's `Content-Type`, its own ETag and
`Vary: Accept-Encoding`. Other clients get the plain file. A `.gz` alone (no
plain file) is served to gzip clients and is a 404 for the rest, so a deploy
can keep only the compressed copy to save flash. A `.gz` older than its plain
file is treated as stale and ignored. Nothing is compressed on the fly:
produce the siblings at build time (`gzip -9 -n -k file`).

```js
server.serveStatic("/var/www", "/static")   // GET /static/app.css -> /var/www/app.css
server.serveStatic("/var/www/app", "/", "index.html")   // GET /settings (a page) -> index.html
server.serveStatic("/var/www/app", "/", (req) => ({ type: "text/html", body: render(req.path) }))
```

**Streaming** (chunked transfer). `stream(method, path, handler)` hands the
handler a responder — `handler(req, res, ...captures)` — for writing a response
incrementally, including across event-loop turns (timers).
`Transfer-Encoding: chunked`. `<arg>` path captures work as in `route()` (extra
args after `res`, plus `req.params`).

```js
server.stream("GET", "/events", (req, res) => {
    res.writeHead(200, "text/plain")          // status + mime (or a headers object)
    let n = 0
    const iv = setInterval(() => {
        res.write("tick " + n + "\n")         // string or ArrayBuffer
        if (++n === 3) { clearInterval(iv); res.end("bye\n") }
    }, 50)
})
```

`res.write`/`res.end` auto-begin the response if `writeHead` was skipped.

When the client leaves, `res` emits `closed`: stop producing there. `res.write()`
returns `false` from then on, and after `end()`. For a client that reads slower than
you write, look at `res.bytesToWrite()` (bytes waiting in memory) or the `bytesWritten`
signal, and hold back:

```js
server.stream("GET", "/feed", (req, res) => {
    const iv = setInterval(() => { if (res.bytesToWrite() < 1e6) res.write(nextChunk()) }, 20)
    res.closed.connect(() => clearInterval(iv))
})
```

A handler that throws (or whose Promise rejects) before it wrote anything answers 500;
later, the connection closes without the final chunk, so the client sees that the
answer is incomplete.

Handlers run on the main thread — safe to touch any binding. See
`examples/http-server.js`.

**WebSocket.** `ws(path, handler)` registers a WebSocket endpoint (exact path,
no captures). Only registered paths upgrade; every other path stays plain HTTP.
On upgrade, `handler(socket)` runs with a socket exposing `send(text | ArrayBuffer |
typed array)`, `close()`, `path()`/`url()`/`peerAddress()`, `requestHeaders()`
(the upgrade request's headers as `{name: value}`, names lowercased), and the
signals `message` (text), `binaryMessage` (ArrayBuffer), `closed` — connect them
with Qt's `.connect`.

```js
server.ws("/echo", socket => {
    socket.message.connect(text => socket.send(text.toUpperCase()))
    socket.closed.connect(() => console.log("bye"))
})
```

Both sockets also expose `ping(payload?)` (the peer's reply arrives as the
`pong` signal with the round-trip in ms) and `close(code = 1000, reason)` for a
custom WebSocket close code; the `closed` signal carries `(code, reason)`. `close()`
goes out behind everything still unsent, and gives up on a peer that has read nothing
for five seconds; `abort()` drops it all at once.

`send()` returns the bytes handed over, 0 when there is no connection. A message sent
before `connected` is lost, with a warning. What a slow peer has not taken yet waits in
memory: `bytesToWrite()` says how much, `bytesWritten` when some of it went. Both work
over TLS too.

The same plugin ships the outbound client, `WebSocket`: `open(url)`, `send(...)`,
`ping(...)`, `close(...)`, plus `connected`/`message`/`binaryMessage`/`pong`/
`closed`/`error`/`sslErrors` signals. `open()` on a client that is still connected
aborts that connection first (`closed`). It takes messages of up to 32 MiB
(`setMaxAllowedIncomingMessageSize(bytes)`, -1 for no limit).

`open(url, options)` is the two-argument form for a handshake that needs more
than a URL:

```js
c.open("wss://device:4242/screen", {
    headers:  { Authorization: "Bearer " + token },  // credentials, never in the URL
    caFile:   "/etc/ssl/device-ca.pem",              // REPLACES the system CAs (pinning)
    insecure: false                                  // true = accept any certificate
})
```

**A byte stream over a socket.** Both the server-side socket and the client
expose `device()` — a `QIODevice` view of the socket's **binary** channel, for a
consumer that wants bytes rather than messages (a `Tui` `Screen`'s `ttyDevice`,
which is how `qorejs --serve` puts a terminal on a WebSocket). Inbound binary
payloads concatenate into one stream; text messages are untouched and stay on
`message`, so one socket carries a byte stream and a control channel at once.
Script-facing helpers on the device: `readAllBytes()`, `writeBytes(data)`,
`available()`, plus the `readyRead`/`readChannelFinished` signals.

```js
const { WebSocket } = require("qore:httpserver")
const c = new WebSocket()
c.connected.connect(() => c.send("hello"))
c.message.connect(text => console.log("echo:", text))
c.open("ws://127.0.0.1:8080/echo")
```

See `examples/http-websocket.js`.

**Limits.** What one client can make the server keep in memory, in bytes; -1 means no
limit:

| setting | default | over it |
|---------|---------|---------|
| `setMaximumBodySize(bytes)` | 32 MiB | the request is answered 413, before any handler runs |
| `setMaxAllowedIncomingMessageSize(bytes)` | 32 MiB | the WebSocket is closed with code 1009 |
| `setMaximumBacklog(bytes)` | -1 | a WebSocket peer with more than this unread is dropped at the next `send()`: `closed(1008, …)` |

The two WebSocket settings apply to connections accepted from then on. Set a backlog
limit when you broadcast to peers you do not know; without one, a peer that stops
reading grows the process for as long as you send.

**Idle connections.** `setKeepAliveTimeout(seconds)` (default 60, -1 = no limit) is how
long a connection may stay without a request, or without its answer being read. Every
byte buys a millisecond, so a slow but steady upload goes on. WebSockets and requests your
handler still works on do not count. When the process runs out of files (`ulimit -n`), the
server closes the connections that have been idle longest, so a new client is served
however many others hold a connection open. Without idle ones it takes no new connection until
there are files again, and so does a `QTcpServer`.

An accepted `WebSocket` that is closed can still be called: `send()` returns 0 and warns.

**HTTPS.** `listenTls(certFile, keyFile, host = "0.0.0.0", port = 0, keyAlgo =
"rsa", passphrase = "")` binds over TLS instead of `listen()`: it loads the PEM
certificate + private key and serves through a `QSslServer`. If an intermediate CA
signed the certificate, put the intermediate after it in the same file. `keyAlgo` is
`rsa`/`ec`/`dsa`. Returns 0 on any load/listen failure (a warning names the
cause). Routes, static, streaming, and `ws` (→ `wss://`) all work unchanged over
the encrypted transport.

```js
const port = server.listenTls("cert.pem", "key.pem", "0.0.0.0", 8443)
```

**Gating the upgrade.** `setWebSocketAuth(fn)` installs an optional check that
runs *before* a WebSocket connection exists: `fn(req)` gets the same request
object a route handler sees (`path`, `query`, `headers`, …; there is no body at
upgrade time). Only `true` accepts. `{status, reason}` refuses with that status, `false` and
everything else (`""`, `1`, an object, a forgotten `return`) with 403, and so does a hook that
throws or returns a Promise (fail closed: the answer is needed at once).
Path routing still comes
first — an unregistered path is denied without consulting the hook.

```js
server.setWebSocketAuth(req => {
    const auth = req.headers.authorization || ""
    return auth === "Bearer " + secret ? true : { status: 401, reason: "unauthorized" }
})
```

In `req.headers` the names are lowercase, here and in a route handler. A header that came several times
is one value with commas (`cookie`: semicolons), so check for that where a second copy could be forged.

The hook and the `ws()` handler share nothing but the socket, so a handler that
needs to know *who* the hook admitted reads the credential again from
`socket.requestHeaders()` — the same headers, kept on the accepted socket.

### `Qore.JLink`

SEGGER RTT — a ring buffer in target RAM that a debug probe reads without halting
the CPU, used by embedded targets with no spare UART. RTT has many channels;
Zephyr conventionally puts its shell on channel 0 (up+down) and its log backend
on channel 1 (up only).

| JS (`require('qore:jlink')`) | QML (`import Qore.JLink`) |
|------------------------------|---------------------------|
| `RttSession` (`open`/`close`/`channel`, `jlinkAvailable`/`jlinkLibraryPath`/`jlinkVersion`; properties `transport`, `connected`, `errorString`, `pollInterval`, `libraryPath`, `lineEnding`, `description`; signals `opened`/`closed`/`error`/`warning`) | `RttSession` |

**Two transports, one API.** The transport is named only in the `open()` option
map; everything after that is transport-agnostic.

```js
const { RttSession } = require("qore:jlink")
const s = new RttSession()

// via openocd's `rtt server` pipes — no SEGGER software needed
s.open({ transport: "tcp", host: "127.0.0.1", ports: { 0: 9090, 1: 9091 } })

// or straight off the probe, dlopening the user's own libjlinkarm.so
s.open({ transport: "jlink", device: "NRF52840_XXAA", interface: "swd", speed: 4000 })

const log   = s.channel(1)       // up-only  (down < 0 ⇒ read-only)
const shell = s.channel(0, 0)    // up+down
log.textReceived.connect(line => Log.inject({ level: "inf", category: "rtt", msg: line }))
shell.writeLine("kernel version")
```

`channel(up, down)` returns the **same object** for a given up channel every
time, and channels outlive `open()`/`close()` — so a UI keeps its bindings and
its scrollback across a reconnect. Each carries `dataReceived(ArrayBuffer)` (raw
bytes as read) and `textReceived(string)` (complete UTF-8 only: a multi-byte
sequence straddling two reads is withheld until it completes, rather than
showing replacement characters).

**`open()` never throws and returns `false` on any failure**, setting
`errorString` — including when SEGGER's library is simply not installed. That is
deliberate: a UI can start anyway and say "J-Link tools not found — use `--tcp`"
rather than dying. `jlinkAvailable()` reports the same fact without attempting a
connection.

Things worth knowing before you build on it:

- **`libjlinkarm.so` is never linked**, only located and dlopen'd at runtime
  (explicit `libraryPath` → `$QOREJS_JLINK_LIB` → `$SEGGER_JLINK_PATH` →
  `ld.so.conf` → `/opt/SEGGER/JLink*/`). An explicitly named path is
  authoritative: if it fails to load, the search stops rather than silently
  binding a different library. The plugin therefore builds, and its TCP
  transport works fully, on a machine that has never seen SEGGER software.
- **A probe is an exclusive claim.** openocd and the native transport cannot both
  hold one — stop openocd before using `transport: "jlink"`, and vice versa.
- **The native transport is a process-wide singleton.** libjlinkarm keeps one
  global connection with no handle parameter, so a second concurrent native
  `open()` fails with *"a J-Link session is already open"*. An API wart inherited
  from the DLL.
- **Over TCP, the down channel must equal the up channel** — an openocd
  `rtt server` writes socket input to the down channel matching its own index, so
  `channel(0, 1)` is not expressible on that transport (it warns and refuses the
  write). The native transport has no such restriction.
- **`pollInterval`** (ms, clamped `[1, 1000]`, default 10) applies only to the
  native transport: RTT has no readiness signal, so it is polled, adaptively —
  a run of empty reads backs off toward 100 ms (or `pollInterval`, if that is
  longer) and any traffic or write snaps back to the floor. It can be changed
  while the session is open. The TCP transport is `readyRead`-driven and ignores it.
- **`open()` for a probe** checks its options before it touches one: `interface`
  is `"swd"` (default), `"jtag"` or `RttSession.SWD` / `.JTAG`, `speed` kHz or
  `"auto"`, `serialNumber` the probe to take. An unknown value, or a serial
  number that is not attached, fails; it never falls back to another probe.
- **`write()` and `writeLine()` take everything or nothing.** The target's input
  buffer is small (16 bytes by default); what does not fit follows with the next
  polls. Returns the number of bytes, or `-1`: not a string, `ArrayBuffer` or typed
  array, no down channel, not open, or more than 64 KiB waiting. Input that the
  target does not take for 2 s is dropped with a `warning`.
- **A channel that cannot be read is told once** (`warning`) and polled on, since
  firmware may set it up later. `error` comes when no channel can be read.
- **Over TCP the first channel that closes ends the session**, after the others had
  up to 250 ms to deliver what was still on its way.
- Licensing: no SEGGER material is copied or redistributed here. The library is
  opened from the user's own installation, under whatever licence SEGGER granted
  them; J-Link software is licensed separately and is typically restricted to
  genuine SEGGER hardware.

See `examples/rtt-cli.js` for the `rtt` tool built on this — `probe` / `tap` /
`exec` / `tui` verbs over `lib/cli.js`, where `tui` is the two-pane terminal
(`examples/rtt-tui.qml`).

### `Qore.Bluetooth`

BLE **central** over Qt Bluetooth — on Linux the same BlueZ D-Bus backend
`bleak` uses (BlueZ >= 5.42): scan/observe (manufacturer/service data, RSSI),
connect, GATT service discovery, characteristic read/write (three write
modes), descriptor read/write (notifications via the raw CCCD recipe).
Beacons (incl. LE Coded), the GATT server role and pairing are NOT Qt
Bluetooth here: they talk to BlueZ D-Bus directly — the `LEAdvertisement`,
`GattServer` and `PairingAgent` elements, and three JS modules over
[`Qore.DBus`](#qoredbus), at the end of this section.

| JS (`require('qore:bluetooth')`) | QML (`import Qore.Bluetooth`) |
|----------------------------------|-------------------------------|
| `QBluetoothDeviceDiscoveryAgent` (`start`/`stop`, timeout, signals `deviceFound`/`deviceUpdated`/`finished`/`canceled`/`errorOccurred`) | `BluetoothDeviceDiscoveryAgent` |
| `Bluetooth.central(device[, adapter])` -> controller | `Bluetooth` singleton |
| `QLowEnergyController`, `QLowEnergyService` (enum mirrors; instances come from `Bluetooth.central()` / `controller.createServiceObject()`) | — |
| `LEAdvertisement` (beacon, BlueZ D-Bus; below) | `LEAdvertisement` |
| `GattServer`, `GattService`, `GattCharacteristic`, `GattDescriptor` (peripheral; below) | same |
| `PairingAgent` (below) | `PairingAgent` |
| `LePhy` (below) | `LePhy` |

```js
const { QBluetoothDeviceDiscoveryAgent, Bluetooth,
        QLowEnergyService } = require("qore:bluetooth")

const agent = new QBluetoothDeviceDiscoveryAgent()
agent.deviceFound.connect(function (d) {
    // name/address/deviceUuid/rssi/valid are PROPERTIES, not calls
    console.log(d.name, d.address, d.rssi, d.manufacturerData())
})
agent.setLowEnergyDiscoveryTimeout(5000)
agent.start(agent.LowEnergyMethod)          // observer mode — no connection

// GATT walk (device handle from deviceFound / discoveredDevices):
//   ctrl = Bluetooth.central(device); ctrl.connectToDevice()
//   ctrl.discoveryFinished -> ctrl.createServiceObject(uuid) ->
//   svc.discoverDetails() -> svc.characteristics() ->
//   read/write; notify = writeDescriptor(c.cccd(), "\x01\x00"),
//   stop = "\x00\x00".
```

Things worth knowing:

- **Two naming deviations, both forced by V4.** Qt's
  `deviceDiscovered(QBluetoothDeviceInfo)` / `deviceUpdated(...)` carry a
  VALUE type that cannot cross to JS — the agent re-emits them as
  `deviceFound(JsBluetoothDevice*)` / `deviceUpdated(device, fields)`.
  Same reason the characteristic/descriptor signals carry handles:
  `characteristicChanged(handle, ArrayBuffer)`.
- **Enum values land flat on the wrapper**, as everywhere else in qorejs:
  `QLowEnergyService.WriteWithoutResponse`, not
  `QLowEnergyService.WriteMode.WriteWithoutResponse`; likewise
  `agent.LowEnergyMethod`. Controller/service state and error strings are
  properties (`ctrl.state`, `ctrl.errorString`), while `services()` /
  `characteristics()` / `manufacturerData()` are calls.
- **Handle identity**: a signal's handle is always `===` the handle from
  `characteristics()` / `characteristic(uuid)` / `cccd()` for the same
  characteristic or descriptor. Two characteristics of one UUID (the reports
  of a HID device) have a handle each, but Qt's BlueZ backend reads and
  writes by UUID and always takes the first.
- **What a handle belongs to**: a device to the scan that found it (the next
  `start()` makes new ones), a service object to its link. After a reconnect
  call `createServiceObject()` again: the old object stays `InvalidService`.
- **Values to write** are an `ArrayBuffer`, a typed array, an array of byte
  values (0..255) or a string (UTF-8). Anything else throws a `TypeError`, and
  so does an adapter address that is none.
- A descriptor handle has `uuid`, `name`, `valid` and `value`, like a
  characteristic.
- `manufacturerData()` values are HEX STRINGS keyed by company id, and
  `serviceData()` the same keyed by braced service uuid — a QByteArray
  nested in a QVariant does not reliably convert at the V4 boundary, and
  advertising payloads read better as hex anyway.
- **Scanning sees LE Coded (long range) advertisements too** when the
  adapter has `LECODEDRX` selected (`sudo btmgmt phy`; it is on by default
  where supported) — no API change. Which PHY a report came on is not
  visible above HCI (Qt has no PHY API; BlueZ's Device1 has no PHY).
- Discovery reports CHANGES (`deviceUpdated` when payload/RSSI moves), not
  every packet; `start()` first replays devices BlueZ has cached, with
  rssi 0 — synchronously, inside `start()`.
- `mtu()` is always `-1` on Linux (the BlueZ D-Bus backend does not expose
  the negotiated ATT MTU) — size writes defensively.
- `WriteWithoutResponse` never emits `characteristicWritten` (Qt
  semantics); the CCCD write needs `descriptorWritten` before notify is
  live.
- **Walk unknown peers with `svc.discoverDetails(QLowEnergyService.SkipValueDiscovery)`**,
  one service at a time, then read what you need. A full discovery reads
  every readable value, and a service the peer guards (Android's LE Audio
  services want pairing) stalls that read until BlueZ drops the whole link.
  Calling it from a `characteristicRead`/`Written` handler is fine (the
  binding defers it past a Qt 6.8 queue bug); right after issuing your own
  read/write, wait for that op's signal first.
- **Phones advertise from a rotating random address** — find them by
  `d.name` or `d.serviceUuids()` (braced lower-case, e.g.
  `{0000fff0-0000-1000-8000-00805f9b34fb}`), not a stored address.
- Auto-quit: a scan/connect/detail-discovery retains the tracker, so the
  process stays alive while a conversation is pending (HttpServer shape).
- **From QML**: `import Qore.Bluetooth` gives the agent as an element —
  `BluetoothDeviceDiscoveryAgent { onDeviceFound: (device) => ... }`, then
  `setLowEnergyDiscoveryTimeout(ms)` / `start(LowEnergyMethod)` from a
  zero-interval `Timer`. Beacons, the GATT server and pairing are the
  BlueZ elements below. See `examples/bluetooth-scan.qml` (decodes the
  qorejs beacon), `bluetooth-beacon.qml` and `bluetooth-peripheral.qml`.

#### BlueZ elements: what they share

`LEAdvertisement`, `GattServer` and `PairingAgent` export BlueZ's own
interfaces over QtDBus and register them with BlueZ — both doors
(`import Qore.Bluetooth`, `require('qore:bluetooth').<Name>`), and they run
under `qoreml`. Properties are BlueZ's names, lowerCamel.

- `active` is the wish (`true` registers, `false` unregisters);
  `registered` follows BlueZ. A QML-declared element registers at
  `componentComplete`, a JS-built one as soon as `active` is set.
- **Nothing throws**: a refused option, bad bytes or a BlueZ error emits
  `errorOccurred(message)` (also `errorString`) and drops `active` back to
  false. `released()` fires when BlueZ drops the object (adapter off).
- Keeps the process alive from register until unregistered.
- After a restart of bluetoothd an element registers again. The `lib/bluez-*.js` modules
  below, the same as Promise APIs, do not: take the elements for anything that runs long.
- `adapter` (`"hci0"`); `bus: "session"` is for tests only (no BlueZ
  there: the export stays, a test drives it with gdbus). Any other `bus` but
  `"system"` is an error.
- **Changing `adapter`, `bus`, or a `PairingAgent`'s `capability` or
  `defaultAgent` while registered registers anew** with the new value;
  `registered` is false in between.
- **Requests** (GATT reads / writes, agent decisions) arrive as a signal
  with a request object: answer now — `request.resolve(value)` /
  `request.reject(name[, message])` (`"NotPermitted"` ->
  `org.bluez.Error.NotPermitted`) — or `request.defer()` and answer later
  (a `Timer`, a Promise's `then`). No answer leaves the element's default; a
  script error while the handler runs refuses the request instead. An error name
  D-Bus does not allow (`"not permitted"`) goes out as `Failed`.
  Fields: `address`, `device` (object path), `offset`, `mtu`, `link`,
  `type` (write type), `value` (written bytes, ArrayBuffer),
  `prepareAuthorize`, `passkey`, `uuid`. A deferred request collected unanswered answers
  `org.bluez.Error.Failed`; one not deferred is gone after the handler.

#### Beacons (advertising): `LEAdvertisement`, `lib/bluez-advertisement.js`

Qt's advertiser has no PHY, no service data and no raw AD data, so
advertising goes straight through BlueZ: an `org.bluez.LEAdvertisement1`
object exported and registered with the adapter. No root needed. Two
fronts, same rules (below):

- **`LEAdvertisement` element** (shared rules above). Properties: `type`, `serviceUuids`,
  `manufacturerData`, `solicitUuids`, `serviceData`, `data`,
  `discoverable`, `discoverableTimeout`, `includes`, `localName`,
  `appearance`, `duration`, `timeout`, `secondaryChannel`, `minInterval`,
  `maxInterval`, `txPower`.

  ```qml
  import Qore.Bluetooth
  LEAdvertisement {
      secondaryChannel: "Coded"                  // "" = legacy advertising
      manufacturerData: ({ 0xffff: [0x71, 0x6f, counter] })   // a binding IS the update
      minInterval: 100; maxInterval: 100
      active: true                               // register; false = unregister
      onErrorOccurred: (message) => console.error(message)
  }
  ```

  A property is sent once ASSIGNED (D-Bus has no "absent"; an empty
  `secondaryChannel` / `localName` counts as absent). Bytes: an array of
  byte values, an `ArrayBuffer`, a typed array or a hex string (the form
  the scanner reports); dict keys are the company id / AD type (`0xffff`
  or `"65535"`) or the service uuid. Changes while registered go out as
  ONE PropertiesChanged per event-loop turn. `type` defaults to
  `"peripheral"` (rule below). `txPower` follows BlueZ's write-back.
- **`lib/bluez-advertisement.js`**: the same as a Promise API over
  `qore:dbus`; option names ARE BlueZ's property names, and the property
  set is fixed at construction:

```js
// installed: require("qorejs/bluez-advertisement"); in-tree: "../lib/..."
var LEAdvertisement = require("qorejs/bluez-advertisement").LEAdvertisement;
var adv = new LEAdvertisement({
    Type: "broadcast",                 // non-connectable
    SecondaryChannel: "Coded",         // extended; Coded = LE Coded both channels
    ManufacturerData: { 0xffff: [0x71, 0x6f] },   // ArrayBuffer / typed / array
    MinInterval: 100, MaxInterval: 100, TxPower: 0
});
adv.register().then(function () {
    adv.update({ ManufacturerData: { 0xffff: [0x71, 0x70] } });  // live, no re-register
    adv.txPower();                     // the power BlueZ reports back
});
adv.unregister();                      // Promise; the export keeps the process alive
```

In all three `lib/bluez-*.js` a `register()` or `unregister()` waits for the one
before it, and a registration BlueZ refuses rejects with an `Error` whose
`dbusError` is the D-Bus name (`"org.bluez.Error.Failed"`).


- **Extended (any `SecondaryChannel`) + a name is refused**: BlueZ puts
  `LocalName` / the `local-name` include in a scan response, making the
  advertisement scannable with EMPTY advertising data — and phones do not
  request scan responses on LE Coded (verified: invisible). Carry the
  payload in `ManufacturerData` / `ServiceData`. A scannable extended
  advertisement cannot also carry advertising data (kernel `Invalid
  Parameters`).
- `bluez-advertisement.js`: the property set is fixed at construction;
  `update()` changes values, all of them or, when it throws, none. An object is
  good for one registration: after a refused `register()`, an `unregister()` or a
  release by BlueZ its export is gone. Make a new one to try again.
- **A payload that changes needs `Type: "peripheral"`**: BlueZ re-adds the
  set on every `update()`, and a non-connectable one gets a new random
  address each time — a phone sees a new device per update, its counter
  frozen. Connectable keeps the adapter's address (verified on a phone).
- Re-registering within ~300 ms of another advertisement's `update()` +
  `unregister()` can fail ("Failed to register advertisement") — BlueZ's
  refresh is still in flight.
- `onRelease` (constructor option) fires if BlueZ drops it (adapter off).

See `examples/bluetooth-beacon.js` (module) and `bluetooth-beacon.qml`
(element), both `legacy|1m|2m|coded`.

#### GATT server (peripheral): `GattServer`, `lib/bluez-gatt.js`

Qt's peripheral role on BlueZ reports no connect, no subscribe and no
per-read event, and only advertises legacy. Both fronts register a GATT
application with BlueZ's `GattManager1` instead (ObjectManager root + one
object per service/characteristic/descriptor). No root needed.

**`GattServer` element** (shared rules above): a tree of `GattService` /
`GattCharacteristic` / `GattDescriptor` (default properties; from JS:
`addService` / `addCharacteristic` / `addDescriptor`).

```qml
import Qore.Bluetooth
GattServer {
    active: true
    onConnectionChanged: (address, connected) => console.log(address, connected)
    GattService {
        uuid: "fff0"                                  // primary: true
        GattCharacteristic {
            uuid: "fff1"; flags: ["read", "write", "notify"]
            value: [counter]                          // a binding; pushed while subscribed
            onWriteRequested: (request) => console.log(new Uint8Array(request.value))
            onReadRequested: (request) => request.resolve([counter])   // optional
            GattDescriptor { uuid: "2901"; value: "counter" }          // CCCD: BlueZ adds it
        }
    }
}
```

- `value` takes an ArrayBuffer, a typed array, an array of byte values or a
  **string (UTF-8 text** — unlike advertising data, where a string is hex);
  it reads back as an ArrayBuffer. UUIDs: short or full; `flags` default
  `["read"]`.
- **Reads**: unanswered, `readRequested` serves `value`;
  `request.resolve(bytes)` answers with the WHOLE value — the offset (long
  reads) is applied for you. **Writes**: unanswered (or `resolve()`), the
  bytes are stored into `value`, spliced at `request.offset`;
  `reject("NotPermitted")` refuses. With `request.prepareAuthorize` BlueZ only
  asks whether the write that follows is allowed (a characteristic with the
  `authorize` flag): answer it, nothing is stored.
- `notifying` follows the central's subscription; while true every `value`
  change is a notification / indication, and `notify([value])` pushes even
  an unchanged one.
- `connectionChanged(address, connected)` + `connections` (connected
  addresses): `Device1.Connected` on the adapter, as below. `connections` also
  has the devices that were connected before the server registered. When
  bluetoothd goes, `connections` empties and `notifying` becomes false.
- From JS build the tree with `addService()`, `addCharacteristic()` and
  `addDescriptor()`; `push()` on the list properties does not add.
- The tree (uuids, flags, children) is read at registration; `value` stays
  live. Advertise with an `LEAdvertisement` (`serviceUuids`, `localName` on
  legacy advertising).

**`lib/bluez-gatt.js`**: the same as a Promise API over `qore:dbus`; names
are BlueZ's (`UUID`, `Flags`, `Value`, `ReadValue`, `WriteValue`,
`StartNotify`, `StopNotify`).

```js
var gatt = require("qorejs/bluez-gatt");
var app = new gatt.GattApplication();                // { adapter: "hci0" }
var svc = app.addService({ UUID: "fff0" });          // Primary defaults to true
var ch = svc.addCharacteristic({
    UUID: "fff1", Flags: ["read", "write", "notify"], Value: [0],
    ReadValue: function (options) { return [n]; },   // optional; options.device/.mtu
    WriteValue: function (value, options) {},        // optional; value = ArrayBuffer
    StartNotify: function () {}, StopNotify: function () {}
});
ch.addDescriptor({ UUID: "2901", Value: "counter" });  // CCCD: BlueZ adds it
app.onConnection = function (address, connected) {};
app.register().then(function () { ch.notify([1]); });  // advertise separately
```

- `ReadValue` returns the WHOLE value; the module applies `options.offset`.
  Without `ReadValue` the stored value is served; without `WriteValue` a
  write replaces it (an offset write splices).
- A `WriteValue` with `options["prepare-authorize"]` only asks whether the write
  that follows is allowed (a characteristic with the `authorize` flag): answer it,
  but do not store the value.
- Add services, characteristics and descriptors before `register()`; later they
  throw.
- A `StartNotify` that throws or returns an error refuses the subscription.
  `unregister()` ends one that is on, and calls `StopNotify`.
- `notify(value)` stores it and pushes it only while a central is
  subscribed (`StartNotify`); returns whether it was pushed.
- `ReadValue` / `WriteValue` handlers return a value or a **Promise** of one
  (the reply waits until it settles; `StartNotify`/`StopNotify` are
  synchronous). Throw, return, or reject with `gatt.error("NotPermitted")`
  to answer with `org.bluez.Error.<Name>`; any other rejection answers
  `org.bluez.Error.Failed` with its text.
- `onConnection` follows `Device1.Connected` on the adapter — every link,
  including ones this host opened as a central — and devices BlueZ creates
  already connected (`InterfacesAdded`: a phone's fresh random address).
- Make it connectable with an `LEAdvertisement` of `Type: "peripheral"`
  (+ `ServiceUUIDs`, `LocalName` on legacy advertising).

See `examples/bluetooth-peripheral.js` (module) and
`bluetooth-peripheral.qml` (elements).

#### Pairing agent: `PairingAgent`, `lib/bluez-agent.js`

Qt 6 has no pairing-agent API. BlueZ runs pairing itself but asks an
`org.bluez.Agent1` for every decision; both fronts export one and register
it with `AgentManager1`.

**`PairingAgent` element** (shared rules above):

```qml
import Qore.Bluetooth
PairingAgent {
    capability: "DisplayOnly"       // DisplayYesNo, KeyboardOnly, NoInputNoOutput,
                                    // KeyboardDisplay (default)
    defaultAgent: true              // + RequestDefaultAgent: decides INCOMING pairing
    active: true
    onPasskeyDisplayed: (address, passkey, entered) => console.log(passkey)
    onConfirmationRequested: (request) => request.resolve(request.passkey === shown)
}
```

- Requests (a request object each; unanswered = **rejected**):
  `passkeyRequested` -> `resolve(0..999999)` (or the fixed `passkey`
  property, `-1` = none), `pinCodeRequested` -> `resolve("1..16 chars")`
  (or `pinCode`), `confirmationRequested` (`request.passkey`),
  `authorizationRequested`, `serviceAuthorizationRequested`
  (`request.uuid`) -> `resolve(true)` accepts, **anything else refuses** (`null` of
  a closed dialog, `resolve()` without a value), and so does `reject("Canceled")`.
- Notices: `passkeyDisplayed(address, passkey, entered)`,
  `pinCodeDisplayed(address, pinCode)`, `canceled()`; `released()`.

**`lib/bluez-agent.js`**: the same as a Promise API; handler names ARE
BlueZ's Agent1 methods.

```js
var bluez = require("qorejs/bluez-agent");     // in-tree: "../lib/bluez-agent"
var agent = new bluez.Agent({
    Capability: "DisplayOnly",                 // DisplayYesNo, KeyboardOnly,
                                               // NoInputNoOutput, KeyboardDisplay
    Passkey: 123456,                           // fixed answer to RequestPasskey
    DisplayPasskey: function (device, passkey, entered) { console.log(passkey); },
    RequestConfirmation: function (device, passkey) { return askUser(passkey); }  // bool or Promise
});
agent.register({ default: true });             // Promise; + RequestDefaultAgent
agent.unregister();                            // Promise
bluez.addressOf(device);                       // object path -> "AA:BB:..."
```

- Handlers get the device object path first and answer with a value or a
  Promise of one: `RequestPasskey` -> 0..999999, `RequestPinCode` -> 1..16
  chars, `RequestConfirmation` / `RequestAuthorization` / `AuthorizeService`
  -> `true` accepts, **anything else rejects** (`null` of a closed dialog, a
  forgotten `return`). `Display*`, `Cancel`, `Release` are notices. Throw, return or reject with `bluez.error("Canceled")`
  for `org.bluez.Error.<Name>`; any other rejection answers `Rejected`.
- **A missing request handler rejects** (except the fixed `Passkey` /
  `PinCode`): nothing pairs unless the script said yes.
- The DEFAULT agent decides incoming pairing (a phone bonding to this host).
  A desktop session already has one; `register({ default: true })` takes over
  until `unregister()` (whether BlueZ then restores the previous default is
  BlueZ's business — unverified here; a desktop agent re-registers on its
  next start).
- A characteristic that needs a bond: `Flags: ["encrypt-read"]` (any
  encryption) or `["encrypt-authenticated-read"]` (passkey / comparison
  pairing, MITM-protected) — and `-write` likewise.

See `examples/bluetooth-peripheral.js secure`.

#### PHY of a link: `LePhy`

Neither BlueZ nor Qt says which LE PHY a connection uses, so this element speaks
HCI to the adapter (`plans/027-wui-local-home.md` §8.3). Sending a command needs
`CAP_NET_RAW` (root on most targets).

```js
var phy = new bt.LePhy();                    // phy.adapter = "hci0"
phy.read("AA:BB:CC:DD:EE:FF");               // {tx: "1M", rx: "1M"} or {error: "..."}
phy.updated.connect(function (address, tx, rx, status) {});   // status 0: done
phy.errorOccurred.connect(function (message) {});
phy.request("AA:BB:CC:DD:EE:FF", "2m");      // "1m" | "2m" | "coded" | a set "2m,1m"
phy.request("AA:BB:CC:DD:EE:FF", "coded", "s8");              // coding "s2" | "s8" | ""
```

- `read()` waits for the controller, up to 1 s. `request()` returns whether the
  command went out; the outcome comes as `updated` or `errorOccurred`.
- `updated` reports every change on the adapter, also one the peer started, with
  the address in upper case.
- It does not keep the process alive.

## Notes

- The singletons (`Sys` / `Crypto` / `Bytes` / `Fs` / `Mime`) are **stateless**
  — no `new`, no retained state; safe to call freely.
- In qorejs, `Sys` / `Crypto` / `Bytes` / `Fs` / `Mime` are bare globals too
  (`Sys` works without `Qore.`); in QML or `qoreml`, reach them as `Qore.Sys`
  etc. after `import Qore`.
- See also: `examples/sysenv.js`, `examples/cpuinfo.js`,
  `examples/sqlite-demo.js`, `examples/csv-to-sqlite.js`, `examples/http-get.js`,
  `examples/udp-logger.js`, `examples/dbus-query.js`, `examples/serial-loopback.js`,
  `examples/tls-https-get.js`, `examples/http-server.js`.
