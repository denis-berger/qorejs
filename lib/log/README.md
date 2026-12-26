# QoreLog

Structured logging for Qt 6 apps, built on Qt's own `QLoggingCategory` and
message-handler machinery. You keep emitting with `qCInfo`, `qCWarning` and
QML `console.*`. QoreLog adds:

- **per-category level gating at runtime** (`setRules("net.debug=true")`);
- **extra sinks (backends)**: files, network (line / JSON / RFC 5424 syslog over
  TCP or UDP), or your own, each with its own category filter;
- **a history ring**: the last 4096 records, queryable from C++ and QML;
- **one dispatch point per process**: C++ and QML records go through the same
  ring, backends and handler chain.

It **chains behind** whatever message handler is already installed, so
existing stdout/stderr output is unchanged.

Dependencies: Qt 6.5+ Core. QML modules add Qt Qml (no QtQuick); the network
sink adds Qt Network. License: MIT.

## Parts

| Piece | What | Link / import |
|---|---|---|
| `libqorelog.so` | `LogCore`, `LogBackend`, `FileBackend`, `LogFilter` | `QoreLog::Core` |
| `libqorelog-net.so` | `NetworkBackend` | `QoreLog::Net` (component `Net`) |
| `Log` QML module | `Log` singleton: loggers, rules, backends, history | `import Log` |
| `Log.Net` QML module | `NetworkBackend {}` element | `import Log.Net` |

Public headers: `<qorelog/log-core.h>`, `<qorelog/log-backend.h>`,
`<qorelog/log-filter.h>`, `<qorelog/file-backend.h>`,
`<qorelog/network-backend.h>`. All types live in `namespace QoreLog`.

`libqorelog.so` is deliberately **shared**. The app, the `Log` plugin and
`libqorelog-net.so` must all reach the same `LogCore`. Don't link it
statically into more than one module.

## Build & install

```bash
cmake -S lib/log -B build-log -DCMAKE_INSTALL_PREFIX=$HOME/.local
cmake --build build-log -j
ctest --test-dir build-log            # QtTest suite
cmake --install build-log
```

| Option | Default | |
|---|---|---|
| `QORELOG_BUILD_QML` | ON | `Log` / `Log.Net` QML modules |
| `QORELOG_BUILD_NET` | ON | `QoreLog::Net` + `Log.Net` (Qt Network) |
| `QORELOG_BUILD_TESTS` | ON standalone | QtTest suite |
| `QML_INSTALL_DIR` | `lib/qt6/qml` | QML import dir, relative to prefix |

The QML plugins are installed with an `$ORIGIN`-relative RUNPATH, so they find
`libqorelog.so` at any prefix.

Inside qorejs it builds in-tree with `add_subdirectory(lib/log)` and takes the
qorejs version.

## Use from CMake

```cmake
find_package(QoreLog REQUIRED)                  # or: COMPONENTS Net
target_link_libraries(app PRIVATE QoreLog::Core) # or: QoreLog::Net
```

`QoreLog_QML_DIR` is set to the installed QML import dir when the package was
built with QML modules. Pass it to `QQmlEngine::addImportPath()` or put it in
`QML_IMPORT_PATH`.

## C++ quickstart

```cpp
#include <qorelog/log-core.h>
#include <qorelog/file-backend.h>

Q_LOGGING_CATEGORY(lcNet, "net")

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    QoreLog::LogCore::installOnce();             // chain behind the current handler
    auto* core = QoreLog::LogCore::instance();

    auto* fb = core->fileBackend("/var/log/app.log");
    fb->setFilter("net.*", QtWarningMsg);         // this sink: net.* from warning up
    core->addBackend(fb);                         // core owns it from here

    core->setRules("net.debug=false");            // source gate, QT_LOGGING_RULES syntax
    qCInfo(lcNet) << "link up";
    qCInfo(core->category("db")) << "a category named at runtime";
    return app.exec();
}
```

Things to know:

- **Backends** run synchronously on the emitting thread, so `emitRecord()` must
  be thread-safe. If `deferred()` returns `true`, the backend is instead drained
  on the main thread from the event loop (the network sink works this way),
  which means records leave only while `exec()` runs. At the end of the process
  (`aboutToQuit`, and `~QCoreApplication` for what comes later) pending records are
  flushed, and `finish()` gives the backends up to a second in all to send them.
- **A backend that logs**: what a deferred one logs while it handles a record goes to
  the others only. For a warning about itself a backend calls `report()`.
- **Ownership**: `addBackend()` takes the backend over. Drop one with
  `removeBackend()`, never with `delete`.
- **Two gates**: the category rules (`setRules`) decide whether a record exists
  at all. Each backend's filter (`setFilter` / `setDefaultLevel`) then decides
  whether that sink gets it.
- **Rules** apply in the order they were set, the last one that matches wins. The
  environment variable `QT_LOGGING_RULES` beats them.
- **History**: `snapshot()` returns the ring as `LogRecord`s, `history(from)` as maps,
  from record number `from` on. The `logged()` signal fires once per event-loop turn
  when new records arrived.
- **Fullscreen UIs** call `setMuteChain(true)`. Records still reach the ring and
  the backends, but stop going to the terminal. A message handler installed on top of
  QoreLog that draws on the terminal itself takes the `logRecordOnly` property of the
  application, a `QtMessageHandler`, when it is installed, and calls that instead of the
  previous handler: a record then, and no output.

## QML quickstart

```qml
import QtQml
import Log

QtObject {
    Component.onCompleted: {
        const net = Log.get("net")
        net.inf("started")
        Log.setRules("net.debug=true")
        net.dbg(() => "lazy: only built when debug is on")
        Log.addBackend(Log.fileBackend("/tmp/app.log"))
    }
}
```

Any QML host can load it: stock `qml`, a C++ `QQmlEngine`, qoreml, or qorejs.
The full `Log` API (levels, lazy messages, JS backends, `NetworkBackend`,
`inject`, per-session origins, `LogView`) is documented in the qorejs logging
guide: [docs/qorejs/14-logging.md](../../docs/qorejs/14-logging.md).

## Examples

Each example exits 0 when it saw what it demonstrates.
[`tests/check-standalone.sh`](tests/check-standalone.sh) builds and runs all of
them against a fresh install.

| Example | Shows |
|---|---|
| [`examples/consumer/`](examples/consumer/main.cpp) | Core only: `qC*`, a `FileBackend` with a category filter |
| [`examples/custom-backend/`](examples/custom-backend/main.cpp) | Subclass `LogBackend`; thread-safety; filter precedence |
| [`examples/network/`](examples/network/main.cpp) | `NetworkBackend` from C++ (JSON over TCP) to a collector |
| [`examples/qml-app/`](examples/qml-app/main.cpp) | C++ `QQmlEngine` + `import Log`: C++ and QML share one ring |
| [`examples/qml/log.qml`](examples/qml/log.qml) | `Log` from plain QML (`qml -I <prefix>/lib/qt6/qml log.qml`) |

```bash
cmake -S lib/log/examples -B build-ex -DCMAKE_PREFIX_PATH=$HOME/.local
cmake --build build-ex -j
./build-ex/qml-app/qorelog-qml-app
```

qorejs-only examples (they use the bare `Log` global or `require('qore:lognet')`)
are in the repo's `examples/`: `log.js`, `log-net-*.js`, `log-syslog-forward.js`.
