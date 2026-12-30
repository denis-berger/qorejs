# Adding a binding

A "binding" is a thin C++ wrapper that makes a Qt class reachable from the V4
JS engine. This is the most common contribution, and the pattern is small once
you've seen it.

## Why wrappers exist at all

V4 does not expose a plain C++ class the way you'd hope. Three limits drive every
wrapper:

1. **V4 only dispatches `Q_INVOKABLE` methods, slots, and `Q_PROPERTY`.** A stock
   Qt class's ordinary public methods (`QFile::readAll`, …) are **invisible** —
   they must be re-declared as `Q_INVOKABLE` forwarders.
2. **Stock Qt classes have no invokable constructor.** You can't `new QFile(path)`
   until a wrapper adds `Q_INVOKABLE JsFile(const QString&)`.
3. **Inherited `Q_ENUM`s DO propagate through `newQMetaObject()`** on Qt 6.8.2 —
   if your wrapper *subclasses* the enum-owning Qt class, its `Q_ENUM`s surface
   unmirrored. **Mirror with a fresh `Q_ENUM` only when there's no inheritance
   path** to the owner: an enum-only stub (the `QIODevice` wrapper, which doesn't
   subclass `QIODevice`), or a plain namespace enum (`tui::Key`).

Keep wrappers **thin**: `Q_INVOKABLE` constructors + method re-exposure + enum
mirrors, nothing more. A wrapper past ~30 lines usually means logic is leaking in
that belongs elsewhere. One Qt class per header pair under `lib/qt-bindings/`.

## The three styles

### Style A — subclass and re-expose

For a `QObject`-derived class, subclass it directly and forward each method as a
one-line `Q_INVOKABLE`. Reference: [`lib/qt-bindings/js-file.h`](../../lib/qt-bindings/js-file.h).

```cpp
class JsFile : public QFile {
    Q_OBJECT
public:
    Q_INVOKABLE JsFile() = default;
    Q_INVOKABLE explicit JsFile(const QString& path) : QFile(path) {}

    Q_INVOKABLE bool       open(int mode)   { return QFile::open(QIODevice::OpenMode(mode)); }
    Q_INVOKABLE QByteArray readAll()        { return QFile::readAll(); }
    Q_INVOKABLE qint64     write(const QByteArray& d) { return QFile::write(d); }
    // …one forwarder per method the script needs…
};
```

`open(int)` takes `int`, not `QIODevice::OpenMode` — the flags arrive from JS as
the mirrored `QIODevice.*` numbers (from `js-io-device.h`) and are cast back.

### Style B — has-a value wrapper

Qt **value types** (`QUrl`, `QDir`, `QDateTime`, `QRegularExpression`, `QLocale`,
`QDataStream`, `QXmlStream*`) aren't `QObject`s. Wrap them as a `QObject`
*holding the value as a member*, and delegate every accessor. Reference:
[`lib/qt-bindings/js-url.h`](../../lib/qt-bindings/js-url.h).

```cpp
class JsUrl : public QObject {
    Q_OBJECT
public:
    Q_INVOKABLE JsUrl() : QObject(nullptr) {}
    Q_INVOKABLE explicit JsUrl(const QString& url) : QObject(nullptr), m_url(url) {}

    Q_INVOKABLE QString scheme() const           { return m_url.scheme(); }
    Q_INVOKABLE void    setScheme(const QString& s) { m_url.setScheme(s); }
    // …mirror the enums locally…
    enum ParsingMode { TolerantMode = QUrl::TolerantMode, /*…*/ }; Q_ENUM(ParsingMode)
private:
    QUrl m_url;
};
```

**Do not use `Q_GADGET`** for value types. A gadget has value semantics on the
JS side — mutations through the wrapper don't persist back onto the JS object. The
`QObject`-with-a-member form gives it identity so `u.setScheme(...)` sticks.

### Style C — async, tracker-retaining subclass

A binding that stays alive across the event loop (a socket, a timer, a watcher)
must **retain the auto-quit tracker** while it has work pending, or the script
auto-quits out from under it. Reference:
[`lib/qt-bindings/network/js-tcp-socket.h`](../../lib/qt-bindings/network/js-tcp-socket.h).

```cpp
class JsTcpSocket : public QTcpSocket {
    Q_OBJECT
    QML_NAMED_ELEMENT(TcpSocket)          // the QML door (see Plugins)
public:
    static void setTracker(EventTracker* t) { s_tracker = t; }
    Q_INVOKABLE JsTcpSocket();
    // …re-expose QIODevice methods; QAbstractSocket's Q_ENUMs are inherited…
private:
    void retainTracker()  { m_alive.begin(this, s_tracker); }    // on connect
    void releaseTracker() { m_alive.end(this, s_tracker); }      // on disconnect, in ~JsTcpSocket()
    static thread_local EventTracker* s_tracker;   // per-thread — quirk #22
    KeepAlive m_alive;
};
```

`KeepAlive` ([`gc-pin.h`](../../lib/qore-core/gc-pin.h)) retains the tracker once, and keeps the garbage
collector from the object for as long. Both calls may come twice.

The tracker is a **`static thread_local`** because Worker threads run their own
engine + tracker ([events](04-runtime-and-events.md)). The host injects it once
via `setTracker()` from `register-all.cpp`. See
[Working with V4 § async](06-v4-quirks.md) for the retain/release timing rules.

### Singletons (for contrast)

A stateless static-utility class (`QSysInfo`, `QStandardPaths`) is exposed as a
`QObject` singleton registered with `newQObject()` — see
[`lib/qore-qml/qore-sys.h`](../../lib/qore-qml/qore-sys.h) for the host-portable
form. `newQObject()` does **not** surface `Q_ENUM`s (unlike `newQMetaObject()`),
so a singleton with enums needs `copyEnumsToJsValue()` (quirk #21).

## `register-all.cpp` — the source of truth for globals

[`lib/qt-bindings/register-all.cpp`](../../lib/qt-bindings/register-all.cpp) is
the single place that turns in-binary wrappers into JS globals. Its
`registerQtBindings(QQmlEngine&, EventTracker&)`:

1. **Guards the tracker binding** — warns if a *different* `EventTracker` is
   already bound on this thread (all engines on a thread must share one — quirk #22).
2. **Injects the tracker** into async wrappers (`JsTimer::setTracker(&tracker)`, …).
3. **Registers each class** as a global:
   ```cpp
   g.setProperty("QFile", engine.newQMetaObject(&JsFile::staticMetaObject));
   ```
   `newQMetaObject` surfaces the `Q_ENUM`s of the class and of its base classes.
   Singletons go through `newQObject()` + `copyEnumsToJsValue()`.

The companion `register-qml-bindings.cpp` (`registerQmlBindings()`) registers the
async types that keep the loop alive (`Process`, `FileSystemWatcher`) as
declarative QML elements on the `Qore` URI. Optional Qt-module bindings are **not**
here — they self-register in their own plugin entrypoints ([Plugins](03-plugins.md)).

## Worked example — add a `QFoo` global

1. **Write the wrapper.** `lib/qt-bindings/js-foo.h` (header-only is fine for a
   thin one), picking the style above. Mirror an enum with a fresh `Q_ENUM`
   only if the wrapper does not inherit from its owner, or Qt declares it without
   `Q_ENUM`. Validate arguments with `engine.throwError(QJSValue::TypeError, msg)` — never
   throw C++ exceptions.
2. **Register it.** In `register-all.cpp`: add `#include "js-foo.h"` and, inside
   `registerQtBindings`, `g.setProperty("QFoo", engine.newQMetaObject(&JsFoo::staticMetaObject));`
   (or `newQObject()` for a singleton). Sources are globbed, so no CMake edit is
   needed for the new header.
3. **Document it.** Add a row to `docs/qorejs/05-qt-surface.md`.
4. **Test it.** `tests/test-foo.js` using `lib/test.js`, exiting 0
   ([build & test](07-build-test-release.md)).

For an *optional* Qt module (Network/Sql/…) it goes in a plugin instead — see
[The `Qore.*` plugins](03-plugins.md).

## Conventions

- Thin wrappers; >~30 lines is a smell.
- One Qt class per file pair under `lib/qt-bindings/`.
- Surface failures via `engine.throwError` or a rejected promise — **no C++
  exceptions**.
- 4-space indent, Qt naming (`camelCaseMethods`, `m_` members).
- Don't shadow `Qt.*` or `console` — they're free from `QQmlEngine`.

## See also

- [`lib/qt-bindings/`](../../lib/qt-bindings/) — every in-binary wrapper.
- [`lib/qore-core/register-util.h`](../../lib/qore-core/register-util.h) — `copyEnumsToJsValue`.
- [Working with V4](06-v4-quirks.md) — the marshalling/enum gotchas in depth.
- `lib/qt-bindings/CLAUDE.md`, "Wrapper class pattern".
