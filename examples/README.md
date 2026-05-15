# dosjs examples

Run any example with `dosjs examples/<name>.js [args]` or make it executable
and invoke it directly via the `#!/usr/bin/env dosjs` shebang.

---

## Hello world

| File | What it shows |
|------|--------------|
| `hello.js` | Minimal script — `console.log`, `argv`, shebang. |
| `hello.qml` | Same in QML mode — `import QtQml`, `Component.onCompleted`. |

---

## Core scripting

### Filesystem

| File | Usage | What it shows |
|------|-------|--------------|
| `ls.js` | `dosjs ls.js [dir]` | `QDir.entryList` with filters/sort, `QFileInfo` metadata. |
| `du.js` | `dosjs du.js [dir]` | Recursive directory size (`QDir` cd/cdUp, `QFileInfo` isDir/size). |
| `find.js` | `dosjs find.js <dir> <pattern>` | `QDir.entryList` with name filters and recursion. |
| `stat.js` | `dosjs stat.js <path>` | `QFileInfo` timestamps (as JS Date), permissions, owner/group, symlink target. |
| `mkdir.js` | `dosjs mkdir.js <dir>` | `QDir` mkdir/mkpath/rmdir/rmpath/exists. |
| `cpuinfo.js` | `dosjs cpuinfo.js` | `QFile` + `QIODevice` flags + `ArrayBuffer.toString()` on `/proc/cpuinfo`. |
| `tee.js` | `dosjs tee.js <cmd> [args…]` | `QProcess` error APIs — `error()`, `errorString()`, `stateChanged`. |
| `watch-dir.js` | `dosjs watch-dir.js [dir]` | `QFileSystemWatcher`, `signalToPromise`, async lifecycle (runs 30 s). |

### Processes

| File | Usage | What it shows |
|------|-------|--------------|
| `run.js` | `dosjs run.js <cmd> [args…]` | Capture stdout/stderr, check exit code — the embedded scripting idiom. |
| `pipe.js` | `dosjs pipe.js` | Write to subprocess stdin via `QProcess.write` + `closeWriteChannel`. |
| `logrun.js` | `dosjs logrun.js` | Redirect child streams to log files via `setStandard{Output,Error}File`. |

### Text / data

| File | Usage | What it shows |
|------|-------|--------------|
| `grep.js` | `dosjs grep.js <pattern> <file…>` | `QRegularExpression` match/capture, line-by-line `QFile` reading. |
| `url-parse.js` | `dosjs url-parse.js <url>` | `QUrl` decomposition, mutation, local-file detection. |
| `timestamp.js` | `dosjs timestamp.js` | `QDateTime` construction, format strings, epoch conversion, date arithmetic. |

### System info

| File | Usage | What it shows |
|------|-------|--------------|
| `sysinfo.js` | `dosjs sysinfo.js` | Full `QSysInfo` surface — hostname, kernel, product, CPU arch. |
| `argv.js` | `dosjs argv.js [args…]` | `argv` global, `__filename`, `__dirname`. |

---

## Timers and async

| File | Usage | What it shows |
|------|-------|--------------|
| `countdown.js` | `dosjs countdown.js` | `setInterval` / `clearInterval` / `setTimeout` chained quit. |
| `timer-objects.js` | `dosjs timer-objects.js` | `QTimer` as a first-class object — `start`, `stop`, `interval` (Q_PROPERTY), `timeout` signal. |

---

## Modules

| File | Usage | What it shows |
|------|-------|--------------|
| `require-demo.js` | `dosjs require-demo.js` | CommonJS `require()` — `.js` and `.json`, relative resolution, module cache. |
| `qt-helpers.js` | `dosjs qt-helpers.js` | Built-in `Qt.*` namespace utilities — `Qt.formatDateTime`, `Qt.md5`, `Qt.btoa`, `Qt.platform`, `Qt.locale`. |

---

## Networking

| File | Usage | What it shows |
|------|-------|--------------|
| `http-get.js` | `dosjs http-get.js <url>` | HTTP GET via `QNetworkAccessManager` — headers, status code, response body. |
| `http-post.js` | `dosjs http-post.js <url> [json]` | HTTP POST with a JSON body and `Content-Type` raw header. |
| `tcp-echo-client.js` | `dosjs tcp-echo-client.js [host] [port]` | `QTcpSocket` — connect, write, read echo, disconnect. Default port: 7000. |
| `udp-logger.js` | `dosjs udp-logger.js [port]` | `QUdpSocket` — bind a port, loop on `readyRead`, print timestamped datagrams. Default port: 9000. Send with `echo "msg" \| nc -u 127.0.0.1 9000`. |

---

## Signal handling

| File | Usage | What it shows |
|------|-------|--------------|
| `signal-handler.js` | `dosjs signal-handler.js` | `onSignal()` — wait for SIGTERM or SIGINT, then exit cleanly. |
| `reload-on-sighup.js` | `dosjs reload-on-sighup.js` | Multiple `onSignal()` calls — SIGHUP reloads config, SIGTERM/SIGINT shuts down. Demonstrates that unregistered signals keep their default action. |

---

## QML mode

| File | Usage | What it shows |
|------|-------|--------------|
| `hello.qml` | `dosjs hello.qml` | Minimal QML — `QtObject`, `Component.onCompleted`, property access. |
| `clock.qml` | `dosjs clock.qml` | Property bindings + `QtQml.Timer` element — `display` recomputes whenever `ticks` changes. |
| `sysinfo.qml` | `dosjs sysinfo.qml` | Qt bindings (`QSysInfo`, `QFile`, `QDir`, `QFileInfo`) called from QML. |

---

## Quick reference

```js
// HTTP GET
var nam = new QNetworkAccessManager();
var reply = nam.get(new QNetworkRequest("http://example.com/"));
signalToPromise(reply, "finished").then(function () {
    console.log(reply.statusCode(), reply.readAll().toString());
    exit(0);
});

// TCP client
var sock = new QTcpSocket();
sock.connected.connect(function () { sock.write("hello\n"); });
sock.readyRead.connect(function () {
    console.log(sock.readAll().toString());
    sock.disconnectFromHost();
});
sock.disconnected.connect(function () { exit(0); });
sock.connectToHost("127.0.0.1", 7000);

// POSIX signals
onSignal("SIGTERM", function () { exit(0); });
onSignal("SIGHUP",  function () { reload(); });
```
