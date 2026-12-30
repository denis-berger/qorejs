# qt-bindings — wrapper rules

## Wrapper class pattern

For QObject-derived Qt classes, subclass directly:

```cpp
class JsFile : public QFile {
    Q_OBJECT
public:
    Q_INVOKABLE JsFile() = default;
    Q_INVOKABLE explicit JsFile(const QString& path) : QFile(path) {}
};
```

- **Value types** (`QDir`, `QFileInfo`, `QUrl`, `QDateTime`,
  `QRegularExpression`): wrap as a **`QObject` subclass with a member**. Do NOT
  use `Q_GADGET` — value semantics, mutations don't persist on the JS object.
- **Static-utility classes** (`QSysInfo`, `QStandardPaths`): `QObject` wrapper
  forwarding statics as `Q_INVOKABLE`, registered via `engine.newQObject()`.
- **Enum-only wrappers** (`QIODevice`, `QNetworkReply`): just the enum mirror.
- **Wrappers stay thin**: `Q_INVOKABLE` constructors + re-exposure of
  non-invokable methods. > ~30 lines means something is off.
- **One Qt class per pair of files.**
- **`register-all.cpp` is the source of truth for the eager Core+Qml globals.**
  Optional `Qore.*` plugins (`network`, `sql`, `dbus`, `serial`, `httpserver`,
  `lognet`, `jlink`, `bluetooth`) self-register in their own `*-entrypoint.cpp`
  (namespace for `require('qore:<name>')`, via `extern "C"
  qorejs_register_module(engine, tracker)`; tracker pointer crosses the
  boundary) + `QML_NAMED_ELEMENT` types (`import Qore.<Name>`, runs under
  `qoreml`). Never add them to `register-all.cpp`. Exception: `lognet` is a
  require-only shim over `QoreLog::Net` (no qmldir; the loader falls back to
  `Qore/LogNet/libqore-lognet.so`) — its QML door is `import Log.Net`
  (`lib/log/qml-net`).
- `Process`/`FileSystemWatcher` QML registration: `register-qml-bindings.cpp`.
- A binding that retains the tracker must `GcPin` its wrapper: `KeepAlive`
  (`lib/qore-core/gc-pin.h`) does both.
- Destructors run with the resource still live (exit, `Session.destroy()`), so a
  wrapper deletes the children that call back into it and drops its own signal
  connections itself: base-class destructors run when its members are gone.
  Tested in `tests/test-exit-live-objects.sh`; run the suite under ASAN after a
  change to teardown.
- The engine is `engineOf(this)` (`js-bytes.h`), never a pointer set at registration:
  the last `require()` on the thread, often a session's, would win. A constructor has
  none yet: it cannot throw (`throwFor()` warns there) nor `GcPin`; the first call that
  needs what is missing throws.
- Bytes from a script come in as a `QJSValue` through `bytesArg()` (`js-bytes.h`; `write`
  is `writeArg()`), never as a `QByteArray` parameter: V4 makes an empty one of a typed
  array, silently. A size goes through `readSize()`: Qt allocates it first, and aborts.
  The same for an array or object in a `QVariant` parameter: it is a `QJSValue` in there.
- Bytes to a script go out through `toScript()`: V4 makes a detached buffer of a null
  `QByteArray` (#44). The header-only `js-bytes.h` is also for `lib/qore-qml`.
- Never `setParent()` an object a script holds to keep it alive: it then dies with its
  parent. Hold the script's `QJSValue` of it (`JsTextStream`) and watch `destroyed`.
- A socket releases the tracker on `stateChanged(Unconnected)`: `disconnected` never
  comes for a connection that never was.
- HttpServer API: `docs/qorejs/06-qore-namespace.md`. Pieces: `HttpConnection` (one per
  accepted socket: body limit, keep-alive time, `closed`, bytes unsent; Qt shows none of it
  before 6.10),
  `HttpAnswer` (the one place a response is written, HEAD included), `StaticMount`,
  `JsWebSocket`. Never `setReadBufferSize()` on its sockets: Qt waits for the whole body
  there and stalls. Memory bounds: `tests/test-http-limits.sh`, idle connections and
  files: `tests/test-http-idle.sh`.
- A `QTcpServer` of ours has an `AcceptGuard` (`accept-guard.h`): Qt does not notice when
  `accept()` finds no free file, and spins.

## V4 quirks for bindings (numbers per `plans/014-v4-quirks.md`)

1. **Inherited `Q_ENUM`s DO propagate through `newQMetaObject()`** (≥2 hops).
   Subclass, don't mirror. Mirror only with NO inheritance (`JsIoDevice`,
   `JsKeys`) or when Qt declares no `Q_ENUM` (`BindMode`, serial `OpenModeFlag`,
   `JsNetworkAccessManager::Operation`) or it's `Q_ENUM_NS` (`SslProtocol`).
   Composition wrappers mirror with `= Qt::X`.
10. **`QStringList` return is not `Array.isArray`** but has `Array.prototype`.
11. **Overloads dispatch by arity and `int`/`QString`** — test each overload.
    Can't disambiguate `qint64` vs `double` — one `double` overload routing
    internally (`js-locale.h`). Never name a method `toString` — use
    `format`/`formatNumber`: V4's own calls the one without parameters.
12. **Wrapper objects can't be passed as `const JsFoo&`** — use `JsFoo*`,
    `QObject*`, `QString`, or primitives.
13. **`Q_PROPERTY` shadows same-name `Q_INVOKABLE`** — one or the other.
14. **`QFile::atEnd()` is true at once on `/proc` files** — loop on
    `readLine()` length, or `readAll()`.
15. **Forwarding `QTimer::start`?** Declare both `start(int)` and `start()`.
16. **On a raw `QObject*` returned from `Q_INVOKABLE`, only slots + `Q_PROPERTY`
    are visible** — wrap to re-expose methods (`JsNetworkReplyWrapper`).
18. **`QDBusArgument >> QVariant&` only works for variant type `v`** — use typed
    `>>` (`convertDbusArgument()`).
19. **Don't subclass `QDBusInterface`** (dynamic metaobject crashes V4) — compose.
20. **Inherited `QObject` slots are NOT surfaced by `newQMetaObject()`; inherited
    `Q_PROPERTY`s are.** Re-expose needed slots as `Q_INVOKABLE` forwarders.
21. **`Q_ENUM`s on `newQObject()` singletons are not surfaced** — use
    `copyEnumsToJsValue()` (`register-all.cpp`).
22. **Tracker is per-THREAD**: store `EventTracker*` as `thread_local`
    (`registerQtBindings` warns on mismatch).
40. **JS `null`/`undefined` into a `QString` param is version-dependent**:
    `""` on Qt 6.8, `"null"`/`"undefined"` on 6.12. Where null means "absent",
    take a `QJSValue` and test `isNull()`/`isUndefined()` (`Logger::hexdump`).
41. **Load generated `.qml` from a directory nothing has loaded from yet.**
    Qt 6.12's type loader trusts its cached listing of a directory, so a file
    written after a sibling document loaded fails with "File name case
    mismatch" (`remote-state-host.js` writes served sources to `src/`).
43. **A trailing `undefined` is no argument** when V4 picks an overload, and a C++
    default argument is one: `resolve(undefined)` arrives as `resolve()`.

## Plugin-specific rules

- **Bluetooth** (`plans/025-bluetooth.md`): central GATT validated against a
  phone. `discoverDetails(SkipValueDiscovery)` is deferred one loop turn
  (Qt 6.8 BlueZ flags the controller-wide queue's last job — keep it).
  Value-type signal args (`QBluetoothDeviceInfo`, `QLowEnergyCharacteristic`)
  can't cross to JS — re-emit with a cached QObject handle (`===`-stable),
  refreshed before each emit; return nested `QByteArray`s as hex strings.
  Never key a handle by UUID (every notifying characteristic has a CCCD of the
  same one): compare as Qt does (`handleOf`). Handles end with their scan or link
  and go to the garbage collector (`CentralUtil::leaveToScript`).
  The BlueZ elements (`LEAdvertisement`, `GattServer` + `Gatt*`,
  `PairingAgent`) are NOT Qt wrappers: they export BlueZ's interfaces over
  QtDBus themselves (plugin links Qt6::DBus) on the `JsBluezObject` base
  (state machine; subclass destructors call `shutdown()`). A registered one
  survives a bluetoothd restart (state `Lost`, watches `org.bluez`; a
  Release while registered waits 1 s for the name to go) — tested against
  `tests/helpers/fake-bluez.py` (`test-bluez-restart.js`). What a registration was
  made with (`adapterPath()`, `usedBus()`) is not the property: a changed property
  calls `restart()`. The `Gatt*` tree keeps children in `GattChildren` and weak
  pointers, a script may destroy one while BlueZ reads. Check `msg.signature()`
  before reading a `QDBusArgument`: another container crashes in libdbus. Setters never
  throw (QML-created: no engine) — failures go to `errorOccurred` +
  `active = false`. Answer a call with `BluezUtil::answer()` / `refuse()`, never
  `conn.send()`: BlueZ wants none for its notices. Script answers go through `JsBluezRequest`
  (`dispatch`: emit, then the default unless answered / deferred; a script error
  meanwhile, seen by `QQmlEngine::warnings`, refuses). A
  typed array inside a `QVariantMap` arrives as `{ "0": b0, ... }`
  (`BluezUtil::toBytes`). `LePhy` is the one raw-HCI element (BlueZ has
  no PHY API): kernel ABI structs spelled out in the .cpp, handle via
  `HCIGETCONNINFO` (no privilege), commands need CAP_NET_RAW. Tests without a
  radio: `test-bluetooth-crash.sh`, `test-bluetooth-binding.sh`
  (`helpers/fake-ble-peer.py` is a peer for the central, `helpers/hci-shim.c` an
  adapter for `LePhy`).
- **DBus arguments**: libdbus aborts the process over a dict entry or array that was
  begun and not finished, and over an invalid name: check names first, and work a value
  out in full before writing it (`encodeArgument` with a signature, `naturalArgument`
  without). Test: `tests/test-dbus-crash.sh`. Array and dict elements need a Qt metatype
  (`metaTypeFor`), so arrays of structs are refused. Small ints go in a
  `QVariant` via `fromValue` — `QVariant(ushort)` silently becomes `int`.
  What a variant holds is made by `variantContent()` only: bare, because Qt wraps each
  element of a `QVariantMap` / `QVariantList` itself (a `QDBusVariant` in there arrives as
  a variant in a variant). A variant brings its own type, so depth is counted, not left to
  the signature.
- `QDBusAbstractInterface::callWithArgumentList()` drops the interactive authorization flag
  (6.8 to 6.12), and `asyncCallWithArgumentList()` does not cut a method name at the dot,
  which aborts in libdbus. `JsDBusInterface` works around both.
- A Q_INVOKABLE constructor that takes one `QJSValue` makes QML register the type as a
  value type, which does not compile for a QObject: delete the `QJSValue&&` overload
  (`js-dbus-variant.h`). `new` works in QML too, and warns for a `QML_UNCREATABLE` type.
- **DBus export** (`DBusConnection.exportObject`, `QDBusVirtualObject`): answer
  `Introspect` and `org.freedesktop.DBus.Properties` yourself (properties are
  served by `handleProperties`; `GetAll` replies a bare-valued `QVariantMap` —
  a `QDBusVariant` value there would nest v-in-v, only `Get` wraps;
  `objectManager` roots build `GetManagedObjects` in
  `JsDBusObject::managedObjects` from the thread's registered exports: two
  `DBusConnection`s of a bus are one connection to a peer); never
  `setParent()` in a `QQmlListProperty` append callback (runs mid-creation);
  pass `this` as the list's `data`. Delayed replies (`async: true`) keep the
  `QDBusMessage` in a JS-owned `JsDBusPendingReply` (a virtual object's call
  is never auto-answered); never await a JS Promise from C++ (quirk #33) —
  JS calls `resolve`. Qt's in-process loop refuses delayed replies: test
  them from another process.
- **DBus arguments of a call or a signal** go through `DbusMarshal::encodeArguments()`; a
  null signature means natural types, `""` means no arguments.
- **DBus sender**: whoever runs a script function for a peer sets
  `JsDBusVirtualObject::current` in a `CallScope`; `propertiesChanged()` sets it to null.
- **DBus answers**: every answer goes through `answer()` / `answerFor()` in
  `js-dbus-object.cpp`: a reply Qt cannot send is only logged, and the caller would
  wait 25 s. An export, a pending call and a subscription pin their wrapper
  (`hold()`/`letGo()`); a subscription does not retain the tracker. Tests:
  `tests/test-dbus-binding.sh`, `tests/test-bluez-scripts.sh`.
- `lib/bluez-*.js`: `register()`/`unregister()` run through `common.Queue`. A step
  that needs another manager call makes it itself (`_leave()`): waiting for the queue
  inside a step never ends.
- **HttpServer**: Qt answers a refused upgrade without a length and keeps the connection; a proxy
  then waits for ever. `HttpConnection::refusedUpgrade()` ends it.
- **JLink**: `libjlinkarm.so` is dlopen'd, never linked; resolve symbols
  per-symbol across `JLINK_`/`JLINKARM_`. Every signal of a backend may run a handler
  that closes the session or adds a channel: walk copies, look at `m_open` after.
  Test without a probe: `test-jlink-binding.sh` (`helpers/jlink-stub.c`).

## SQLite (QSQLITE)

- DATETIME columns come back as strings — `new Date(str)` or store epoch ints.
- Duplicate column names in `q.record()` collapse to the last value.
- `q.size()` is `-1` for SELECTs; use `numRowsAffected()` for writes.
- `lastInsertId()` truncates silently above 2^53.
- `close()` calls `removeDatabase()` — irreversible.
- V4's `JSON.parse()` makes `""` a null `QString`, which Qt binds as `NULL`: `jsToVariant()` makes
  text non-null. Mind it wherever null means something of its own.
- A connection name belongs to one wrapper (`ownsConnection()`); a query holds the script's
  value of its database and is nobody's child. Qt checks neither the index of `bindValue()`
  nor the lengths in `execBatch()`, and crashes: both are checked here.
