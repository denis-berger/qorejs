# qorejs examples

Run any example with `qorejs examples/<name>.js [args]` or make it executable
and invoke it directly via the `#!/usr/bin/env qorejs` shebang.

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
| `ls.js` | `qorejs ls.js [dir]` | `QDir.entryList` with filters/sort, `QFileInfo` metadata. |
| `du.js` | `qorejs du.js [dir]` | Recursive directory size (`QDir` cd/cdUp, `QFileInfo` isDir/size). |
| `find.js` | `qorejs find.js <dir> <pattern>` | `QDir.entryList` with name filters and recursion. |
| `stat.js` | `qorejs stat.js <path>` | `QFileInfo` timestamps (as JS Date), permissions, owner/group, symlink target. |
| `mkdir.js` | `qorejs mkdir.js <dir>` | `QDir` mkdir/mkpath/rmdir/rmpath/exists. |
| `cpuinfo.js` | `qorejs cpuinfo.js` | `QFile` + `QIODevice` flags + `ArrayBuffer.toString()` on `/proc/cpuinfo`. |
| `tee.js` | `qorejs tee.js <cmd> [args…]` | `QProcess` error APIs — `error()`, `errorString()`, `stateChanged`. |
| `watch-dir.js` | `qorejs watch-dir.js [dir]` | `QFileSystemWatcher`, `signalToPromise`, async lifecycle (runs 30 s). |
| `with-tempdir.js` | `qorejs with-tempdir.js` | `QTemporaryDir` + `QTextStream` — create, populate, list, auto-clean a temp directory. |
| `atomic-write.js` | `qorejs atomic-write.js` | `QSaveFile` — `commit()` replaces target atomically; `cancelWriting()` leaves original untouched. |

### Processes

| File | Usage | What it shows |
|------|-------|--------------|
| `run.js` | `qorejs run.js <cmd> [args…]` | Capture stdout/stderr, check exit code — the embedded scripting idiom. |
| `pipe.js` | `qorejs pipe.js` | Write to subprocess stdin via `QProcess.write` + `closeWriteChannel`. |
| `logrun.js` | `qorejs logrun.js` | Redirect child streams to log files via `setStandard{Output,Error}File`. |

### Text / data

| File | Usage | What it shows |
|------|-------|--------------|
| `grep.js` | `qorejs grep.js <pattern> <file…>` | `QRegularExpression` match/capture, line-by-line `QFile` reading. |
| `url-parse.js` | `qorejs url-parse.js <url>` | `QUrl` decomposition, mutation, local-file detection. |
| `timestamp.js` | `qorejs timestamp.js` | `QDateTime` construction, format strings, epoch conversion, date arithmetic. |
| `hash-file.js` | `qorejs hash-file.js <path>` | `QCryptographicHash` — stream a file in chunks, print SHA-256 hex digest. |
| `elf-header.js` | `qorejs elf-header.js [file]` | `QDataStream` — endian-aware reading of a binary header. |
| `locale-table.js` | `qorejs locale-table.js` | `QLocale` — the same number, date and price in several locales. |

### Settings & config

| File | Usage | What it shows |
|------|-------|--------------|
| `settings.js` | `qorejs settings.js` | `QSettings` + `QStandardPaths` — read/write an INI config, increment visit counter, group access. |
| `xml-config.js` | `qorejs xml-config.js` | `QXmlStreamReader` / `QXmlStreamWriter` — read, change and write an XML config. |

### System info

| File | Usage | What it shows |
|------|-------|--------------|
| `sysinfo.js` | `qorejs sysinfo.js` | Full `QSysInfo` surface — hostname, kernel, product, CPU arch. |
| `sysenv.js` | `qorejs sysenv.js` | Host-portable `Sys`/`Crypto`/`Bytes` singletons — pid/env/cwd/which, UUID + secure random, base64/hex (also via `import Qore`). |
| `argv.js` | `qorejs argv.js [args…]` | `argv` global, `__filename`, `__dirname`. |

---

## Timers and async

| File | Usage | What it shows |
|------|-------|--------------|
| `countdown.js` | `qorejs countdown.js` | `setInterval` / `clearInterval` / `setTimeout` chained quit. |
| `timer-objects.js` | `qorejs timer-objects.js` | `QTimer` as a first-class object — `start`, `stop`, `interval` (Q_PROPERTY), `timeout` signal. |

---

## Modules

### CommonJS (`require`)

| File | Usage | What it shows |
|------|-------|--------------|
| `require-demo.js` | `qorejs require-demo.js` | CommonJS `require()` — `.js` and `.json`, relative resolution, module cache. |
| `qt-helpers.js` | `qorejs qt-helpers.js` | Built-in `Qt.*` namespace — `Qt.formatDateTime`, `Qt.md5`, `Qt.btoa`, `Qt.platform`, `Qt.locale`. |

### ES modules (`.mjs`)

| File | Usage | What it shows |
|------|-------|--------------|
| `esm-demo.mjs` | `qorejs esm-demo.mjs` | Run an `.mjs` main script with native `import`/`export`; use Qt bindings (`QFile`) under module scope. |
| `esm-app.mjs` + `esm-lib.mjs` | `qorejs esm-app.mjs` | Paired library/app modules. `esm-app.mjs` imports `formatNow` and `readLine` from `esm-lib.mjs`. |

`importModule(path)` is also available as a global from any script mode
(JS, QML, `.mjs`) for dynamic ES module loading; resolution mirrors
`require()` (relative to caller, then `QOREJS_PATH`, then the install prefix's
`lib/qorejs/js`, then `/usr/lib/qorejs/js`).

---

## Workers

`Worker` runs a `.js` or `.mjs` script on a dedicated thread with its own
`QQmlEngine` and the full binding surface. Messages cross the thread
boundary as JSON via `postMessage` / `onmessage`.

| File | Usage | What it shows |
|------|-------|--------------|
| `worker-demo.js` + `worker-task.js` | `qorejs worker-demo.js` | Single worker, request/response round-trip. |
| `worker-pool.js` + `worker-pool-task.js` | `qorejs worker-pool.js` | Pool of three workers; round-robin a batch of tasks and collect results. |

```js
// Main thread
var w = new Worker(__dirname + "/worker-task.js");
w.onmessage = function (args) {
    console.log("got:", args[0]);
    w.terminate();
    exit(0);
};
w.postMessage({ value: 21 });

// Worker script
onmessage = function (args) {
    postMessage({ answer: args[0].value * 2 });
};
```

Notes:
- Payloads must be JSON-serializable. Functions, cycles, `QObject*`
  wrappers, and `ArrayBuffer`s won't round-trip — `postMessage` raises a
  `TypeError` from the main side when serialization fails.
- The main script's auto-quit is held off while any `Worker` is still
  running. Call `terminate()` (or let `JsWorker` be GC'd) to release it.

---

## Databases (SQLite)

`QSqlDatabase` + `QSqlQuery` give scripts a thin wrapper over Qt's SQL
module. The SQLite driver (`QSQLITE`) is bundled. BLOB columns
round-trip through `ArrayBuffer ↔ QByteArray`; NULL maps to JS `null`;
DATETIME columns from SQLite come back as ISO strings (re-hydrate with
`new Date(str)`). Each thread must own its own connection.

| File | Usage | What it shows |
|------|-------|--------------|
| `sqlite-demo.js` | `qorejs sqlite-demo.js` | In-memory CRUD — CREATE/INSERT/UPDATE/DELETE inside a transaction with a single prepared statement. |
| `sqlite-persist.js` | `qorejs sqlite-persist.js [msg]` | Persistent SQLite file — append one row per invocation, rerun to see persistence. |
| `csv-to-sqlite.js` | `qorejs csv-to-sqlite.js <input.csv> <output.db> [table]` | Stream a CSV into SQLite via `QFile` + `QTextStream` + a prepared INSERT inside a transaction. |
| `http-cache.js` | `qorejs http-cache.js <url> [cache.db]` | SQLite-backed HTTP cache — BLOB column stores the body; second run serves on 304. |
| `journal.js` | `qorejs journal.js {add MSG\|list\|since 1h\|clear}` | Timestamped journal — date arithmetic against ISO strings. |
| `proc-snapshot.js` | `qorejs proc-snapshot.js [output.db]` | Walk `/proc/*/status`, insert one row per PID, query top-RSS and state counts. |
| `sqlite-worker.js` + `sqlite-worker-task.js` | `qorejs sqlite-worker.js` | Main thread enqueues work in SQLite; a `Worker` processes rows with its own connection. |
| `sqlite-repl.js` | `qorejs sqlite-repl.js [db] < script.sql` | 50-line `sqlite3`-style REPL — read SQL from stdin, print rows as TSV. |

```js
var { QSqlDatabase, QSqlQuery } = require("qore:sql");

// CRUD with a prepared statement, in a transaction
var db = new QSqlDatabase("QSQLITE");
db.setDatabaseName(":memory:");
db.open();

var q = new QSqlQuery(db);
q.exec("CREATE TABLE people (id INTEGER PRIMARY KEY, name TEXT, age INTEGER)");

db.transaction();
q.prepare("INSERT INTO people (name, age) VALUES (:n, :a)");
[["alice", 30], ["bob", 24]].forEach(function (row) {
    q.bindValue(":n", row[0]);
    q.bindValue(":a", row[1]);
    q.exec();
});
db.commit();

q.exec("SELECT id, name, age FROM people");
while (q.next()) console.log(q.record());

// Error reporting
if (!q.exec("BAD SQL")) console.error(q.lastError().text);

// BLOB column — ArrayBuffer round-trips automatically
q.exec("CREATE TABLE b (data BLOB)");
q.prepare("INSERT INTO b (data) VALUES (?)");
q.bindValue(0, new Uint8Array([0,1,2,255]).buffer);
q.exec();
q.exec("SELECT data FROM b"); q.next();
console.log(new Uint8Array(q.value(0)));   // Uint8Array(4) [0,1,2,255]
```

Notes:
- `db.close()` is irreversible: it also calls `QSqlDatabase::removeDatabase()`
  to free the registry slot. Construct a new `QSqlDatabase` to reopen.
- `q.size()` is `-1` on SQLite SELECTs (the driver doesn't report row
  counts before iteration). Use `numRowsAffected()` for writes.
- Duplicate column names in `record()` collapse to the last value — use
  `value(i)` by index or alias the columns.

---

## Networking

| File | Usage | What it shows |
|------|-------|--------------|
| `http-get.js` | `qorejs http-get.js <url>` | HTTP GET via `QNetworkAccessManager` — headers, status code, response body. |
| `http-post.js` | `qorejs http-post.js <url> [json]` | HTTP POST with a JSON body and `Content-Type` raw header. |
| `tcp-echo-client.js` | `qorejs tcp-echo-client.js [host] [port]` | `QTcpSocket` — connect, write, read echo, disconnect. Default port: 7000. |
| `udp-logger.js` | `qorejs udp-logger.js [port]` | `QUdpSocket` — bind, loop on `readyRead`, print timestamped datagrams. Default: port 9000. Send with `echo "msg" \| nc -u 127.0.0.1 9000`. |
| `port-scan.js` | `qorejs port-scan.js [--start N] [--end N] <host>` | Blocking `QTcpSocket` + `QCommandLineParser`. |
| `tls-https-get.js` | `qorejs tls-https-get.js [host] [path]` | `QSslSocket` — a handshake and an HTTP request by hand. |
| `http-server.js` | `qorejs http-server.js` | `HttpServer` — routes, JSON, streaming and static files, asked by its own client. |
| `http-websocket.js` | `qorejs http-websocket.js` | `HttpServer.ws()` and the `WebSocket` client, one echo. |
| `telnet-repl.js` | `qorejs telnet-repl.js [port]` | A REPL over telnet; every connection has a `Session` of its own. |

## Serial port

| File | Usage | What it shows |
|------|-------|--------------|
| `serial-loopback.js` | `qorejs serial-loopback.js` | `QSerialPortInfo` and `QSerialPort` — lists the ports, then sends a line through a pair made by `socat`. |

## Logging over the network

See [`docs/qorejs/14-logging.md`](../docs/qorejs/14-logging.md); `log.js` shows the log itself.

| File | Usage | What it shows |
|------|-------|--------------|
| `log.js` | `qorejs log.js` | `Log` — levels, named loggers, sinks. |
| `log-net-forward.js` | `qorejs log-net-forward.js [host] [port]` | A device that sends its log to a collector (`Log.Net`). |
| `log-net-collector.js` | `qorejs log-net-collector.js [port]` | The collector, a plain `QTcpServer`. |
| `log-net-tail.js` | `qorejs log-net-tail.js [port]` | A device whose log anybody can read with `nc`. |
| `log-syslog-forward.js` | `qorejs log-syslog-forward.js [host] [port] [tcp\|udp]` | The same to a syslog server, RFC 5424. |

## Hierarchical CLI

See [`docs/qorejs/15-cli.md`](../docs/qorejs/15-cli.md). The first four run a few commands by
themselves and print the answers; the others are for a terminal (`?` and Tab help there).

| File | Usage | What it shows |
|------|-------|--------------|
| `cli-explorer.js` | `qorejs cli-explorer.js` | The command tree over plain data. |
| `cli-live.js` | `qorejs cli-live.js` | A tree over what the kernel says now (`cli.live`). |
| `cli-qobject.js` | `qorejs cli-qobject.js` | A tree over an object and its properties (`cli.qobject`). |
| `cli-sql.js` | `qorejs cli-sql.js [db-path]` | A tree over a table in SQLite (`cli.sql`), kept from run to run. |
| `cli-tui.js` | `qorejs cli-tui.js` | The line front-end: prompt, completion, history. |
| `cli-view.js` | `qorejs cli-view.js` | The full-screen front-end: tables and forms made from the schema. |
| `cli-admin.js` | `qorejs cli-admin.js [--view \| <cli line>]` | Both front-ends and one-shot commands over the tree of `wui/admin-tree.js`, which `wui/cli-admin.qml` shows in a browser. |

------|-------|--------------|
| `cli-explorer.js` | `qorejs cli-explorer.js` | The command tree over plain data, without a terminal. |
| `cli-live.js` | `qorejs cli-live.js` | A tree over what the kernel says now (`cli.live`). |
| `cli-qobject.js` | `qorejs cli-qobject.js` | A tree over an object and its properties (`cli.qobject`). |
| `cli-sql.js` | `qorejs cli-sql.js` | A tree over a table in SQLite (`cli.sql`). |
| `cli-tui.js` | `qorejs cli-tui.js` | The line front-end: prompt, completion, history. |
| `cli-view.js` | `qorejs cli-view.js` | The full-screen front-end: tables and forms made from the schema. |
| `cli-admin.js` | `qorejs cli-admin.js [path verb ...]` | Both of them, and one-shot commands, over the tree of `wui/admin-tree.js`. |

---

## Bluetooth (BLE)

| File | Usage | What it shows |
|------|-------|--------------|
| `bluetooth-scan.js` | `qorejs bluetooth-scan.js [scan-ms]` | BLE observer over `require('qore:bluetooth')` — every nearby device with RSSI and decoded manufacturer data, no connection. The `beacon_scan.py` shape. |
| `bluetooth-gatt.js` | `qorejs bluetooth-gatt.js <address\|service-uuid\|name> [watch-ms] [service...]` | Full GATT walk: connect, list services and characteristics with their property flags (one service at a time, `SkipValueDiscovery`), read the first readable one, then watch the first notifiable characteristic using the raw Qt CCCD recipe (`writeDescriptor(c.cccd(), "\x01\x00")`). Match a phone by name or advertised service — its address rotates. |

| `bluetooth-peripheral.js` | `qorejs bluetooth-peripheral.js [seconds] [secure]` | GATT server through `lib/bluez-gatt.js` + a connectable "qorejs" advertisement: `fff1` read/notify counter (ticks while subscribed), `fff2` write (echoed into `fff1`); logs connect/disconnect, subscribe, reads and writes. `secure` adds `fff3`, readable only after authenticated pairing, and a `lib/bluez-agent.js` agent that prints the passkey to type on the phone. |
| `bluetooth-beacon.js` | `qorejs bluetooth-beacon.js [legacy\|1m\|2m\|coded] [seconds] [tx-dBm]` | Beacon (connectable, so updates keep one address) through `lib/bluez-advertisement.js` (BlueZ D-Bus, no root): manufacturer data `0xFFFF` "qore" + a counter updated every second in place; `coded` = LE Coded long range on both channels. |
| `bluetooth-scan.qml` | `qorejs bluetooth-scan.qml [scan-ms] [qore]` | The observer as a QML document (`import Qore.Bluetooth`, `BluetoothDeviceDiscoveryAgent` element); decodes the qorejs beacon's counter, `qore` shows only those. LE Coded advertisements arrive with no extra setup. |
| `bluetooth-beacon.qml` | `qorejs bluetooth-beacon.qml [legacy\|1m\|2m\|coded] [seconds] [tx-dBm]` | The beacon as QML with the `LEAdvertisement` element (`import Qore.Bluetooth`; also runs under `qoreml` with defaults): `manufacturerData` is a binding on the counter, so every tick IS the update; `secondaryChannel: ""` = legacy. |
| `bluetooth-peripheral.qml` | `qorejs bluetooth-peripheral.qml [seconds] [secure]` | `bluetooth-peripheral.js` as QML with the `GattServer` / `LEAdvertisement` / `PairingAgent` elements: the `fff1` `value` binding on the counter IS the notification, a `Timer` runs while `notifying`; `fff3` needs an authenticated bond, `secure` makes this document the default agent printing the passkey. |

All need a working local adapter (BlueZ, `hciconfig` shows it `UP RUNNING`).
`bluetooth-gatt.js` scans first because `Bluetooth.central()` takes a device
handle from a discovery agent, not a bare address.

## Embedded debugging (SEGGER RTT)

| File | Usage | What it shows |
|------|-------|--------------|
| `rtt-cli.js` + `rtt-tui.qml` + `RttShell.qml` | `qorejs rtt-cli.js probe` | The `rtt` tool: `probe` / `tap` / `exec` / `tui` verbs over `require('qore:jlink')`, hosted on `lib/cli.js`. `tui` is the two-pane terminal (a real VT emulator on the shell channel) that replaces `openocd rtt server` + tmux + two `nc`. `RttShell.qml` is that pane as a plain item, so it runs either as an `InlineRegion` (from a shell) or as a fullscreen modal over the CLI's own prompt (typed at the modal shell). |

Four verbs, one per recurring question:

```
qorejs examples/rtt-cli.js probe                       # attached? claim free?
qorejs examples/rtt-cli.js tap channel=1 file=cap.bin  # RAW wire bytes, no emulator
qorejs examples/rtt-cli.js exec kernel version         # one command, print the reply
qorejs examples/rtt-cli.js tui mode=split              # the interactive terminal
qorejs examples/rtt-cli.js                             # modal shell (? and Tab)
```

Because argv is dispatched as ONE `lib/cli.js` line, the grammar is identical in
a shell script and at the modal prompt — which is why options are `field=value`,
not `--flag`. Connection settings live in `/session` (`set device=NRF52840_XXAA
speed=4000`), default from `$QOREJS_RTT_*`, and `export` / `import file=<path>`
is the saved connection profile. `/status` is the LIVE session object reflected
from its `Q_PROPERTY`s.

Typing `tui` **at the modal shell** works too: `cli.runTui` already owns the
controlling terminal, so the TUI opens as a fullscreen modal over the prompt
(`core.openModal` → `lib/cli-tui.qml` → `RttShell.qml`) instead of as a second
`InlineRegion`, and Ctrl-D returns to the prompt rather than ending the session.
`mode=split` and `mode=both` degrade to `mix` there — while the region is
fullscreen there is no scrollback above it to write the log stream into.

`tap` is the one that pays for itself: it writes `dataReceived` verbatim, with no
VT parser, no UTF-8 reassembly, no ANSI stripping and no line buffering anywhere
in the path — the only way to tell "the device truncated it" from "the display
ate it".

RTT is a ring buffer in target RAM that a debug probe reads without halting the
CPU. Zephyr conventionally splits its shell onto channel 0 (up+down) and its log
backend onto channel 1 (up only), which is exactly the two panes:

```
CONFIG_SHELL_BACKEND_RTT_BUFFER=0
CONFIG_LOG_BACKEND_RTT_BUFFER=1
CONFIG_SHELL_LOG_BACKEND=n
```

Two transports behind one API. **TCP** talks to openocd and needs no SEGGER
software:

```
openocd -f interface/jlink.cfg -f target/nrf52.cfg
> rtt setup 0x20000000 0x40000 "SEGGER RTT"
> rtt start
> rtt server start 9090 0
> rtt server start 9091 1

qorejs examples/rtt-cli.js tui transport=tcp
```

**Native** drops openocd entirely, dlopening the user's own `libjlinkarm.so`.
The probe is an exclusive claim, so openocd must not be running against it:

```
qorejs examples/rtt-cli.js tui device=NRF52840_XXAA speed=4000
```

Keys in `tui`: every keystroke is forwarded RAW to the device's shell (it does
the editing and the echo); Ctrl-C reaches the device, Ctrl-D quits. `mode=`
picks where the log goes — `split` (the real terminal scrollback above the
shell region), `mix` (interleaved into the pane) or `both`.

---

## Signal handling

| File | Usage | What it shows |
|------|-------|--------------|
| `signal-handler.js` | `qorejs signal-handler.js` | `onSignal()` — wait for SIGTERM or SIGINT, exit cleanly. |
| `reload-on-sighup.js` | `qorejs reload-on-sighup.js` | Multiple `onSignal()` — SIGHUP reloads config, SIGTERM/SIGINT shuts down. |

---

## D-Bus

| File | Usage | What it shows |
|------|-------|--------------|
| `dbus-query.js` | `qorejs dbus-query.js` | `QDBusInterface` sync call — list all names registered on the session bus. |
| `dbus-notify.js` | `qorejs dbus-notify.js "Disk full" "on /var" critical` | `QDBusVariant` — a desktop notification whose hints need a byte and a struct. |

```js
var { QDBusInterface } = require("qore:dbus");

// Synchronous call
var bus = new QDBusInterface("org.freedesktop.DBus",
                             "/org/freedesktop/DBus",
                             "org.freedesktop.DBus", "session");
var names = bus.call("ListNames", []);   // returns JS array of reply args
console.log(names[0]);                  // names[0] is the array of name strings

// Async call
bus.callAsync("GetId", [], function (args, err) {
    if (err) { console.error(err); exit(1); }
    console.log("Bus ID:", args[0]);
    exit(0);
});

// Subscribe to a signal
bus.subscribe("NameOwnerChanged", function (sigArgs) {
    console.log("owner changed:", sigArgs[0]);
});
```

## QML mode

| File | Usage | What it shows |
|------|-------|--------------|
| `hello.qml` | `qorejs hello.qml` | Minimal QML — `QtObject`, `Component.onCompleted`, property access. |
| `clock.qml` | `qorejs clock.qml` | Property bindings + `QtQml.Timer` element — `display` recomputes on every tick. |
| `sysinfo.qml` | `qorejs sysinfo.qml` | Qt bindings (`QSysInfo`, `QFile`, `QDir`, `QFileInfo`) called from QML. |
| `qml-import-js.qml` | `qorejs qml-import-js.qml` | QML `import "lib/qml-helpers.js" as H` — native JS-resource import (host-portable, also runs under `qoreml`). |

---

## Cross-mode composition

| File | Usage | What it shows |
|------|-------|--------------|
| `tui-dialog.js` | `qorejs tui-dialog.js` | A plain JS script pops up a modal Tui dialog (`dialog.qml`) via `Qt.createComponent` + `signalToPromise`, gets the answer, then pops up a **second** — "modal, then resume". Needs a real terminal. |
| `repl-picker.qml` | `Qt.createComponent(...)` at the `qorejs -i` prompt | A modal opened from the REPL; the answer comes back to the prompt. |
| `tui-replay.js` + `tui-replay.qml` | `qorejs tui-replay.js` | Drives a `Screen` with keys from a script and prints what is on it — the way the TUI tests work. |
| `remote-screen.js` | `qorejs remote-screen.js [--serve [qml]]` | Serves a Tui `Screen` over a TCP socket instead of the local terminal, via the `ttyDevice` property (StreamTty seam). The default payload is `remote-screen.qml` — a live demo (clock + tick counter + keyboard-navigable theme picker). Self-contained loopback by default (runs unattended). `--serve` skips the loopback client and waits for a real external client (`tui/remote-screen-client.qml`) — and takes any Screen-rooted `.qml` as its payload, so it can serve the **whole widget gallery** or any other Tui example remotely: `qorejs remote-screen.js --serve examples/tui/tui-gallery.qml`. |
| `tui/remote-screen-client.qml` | `qorejs tui/remote-screen-client.qml <host> <port>` | Interactive client that drives a `remote-screen.js --serve` host from a real terminal: connects, sends the §7.1 handshake, renders the remote ANSI verbatim, forwards local keystrokes as framed control messages, and resizes in-band on SIGWINCH. Uses `LocalTerminal` (raw termios + alt-screen + crash-safe restore, composed from the Tui `LocalTtyAnsiTty`). Press `q` to disconnect (the host tears the session down and waits for the next client). |
| `tui/multi-remote-screen.js` | `qorejs tui/multi-remote-screen.js` | Serves **N** independent Tui `Screen`s from one process — one per TCP connection (`multi-remote-screen.qml`), each carrying a distinct session id. Each loopback client opens with the §7.1 control handshake before its session renders. The keystone of the §6 registry work: with `s_active` replaced by a registry, StreamTty screens (which own no controlling terminal) coexist on one event loop. Self-contained loopback (3 clients). |

### Driving a remote Screen interactively

`remote-screen.js` ships as a self-contained loopback demo, but add `--serve` and
it waits for external clients. `tui/remote-screen-client.qml` is that client — a
real terminal bridge. Run them in two terminals:

```bash
# terminal A — serve the default live demo (prints the port, then waits)
qorejs examples/remote-screen.js --serve

# terminal B — attach and drive (replace <port> with A's port); press q to quit
qorejs examples/tui/remote-screen-client.qml 127.0.0.1 <port>
```

`--serve` takes any Screen-rooted `.qml`, so you can drive any Tui example
remotely — e.g. the full widget gallery:

```bash
qorejs examples/remote-screen.js --serve examples/tui/tui-gallery.qml
```

The bridge sends the qorejs control handshake (`cols`/`rows`/`tier` from this
terminal), renders the host's ANSI verbatim, forwards each keystroke as a framed
control message, and re-handshakes the size on `SIGWINCH`. The local terminal is
restored on disconnect (or crash) via `LocalTerminal`'s `RawMode` atexit/signal
hook. The host serves one session at a time and stays up for the next client
after a disconnect; a payload that calls `Qt.quit()`/`exit()` ends the host. A
raw terminal (`nc`/telnet) cannot attach directly — the StreamTty speaks the
length-prefixed control protocol, not raw bytes.

---

## TUI examples

All TUI examples live under `examples/tui/`, use `import Tui`, and run as
`qorejs examples/tui/<file>.qml`.
Non-visual QtQml elements (`Timer`, `Binding`, `Connections`) can be placed
directly inside `Screen` — TUI items go to the visual tree, other objects
go to a resources list (same as QtQuick's `data` property).

### Running the Tui module under any QML host

`Tui` is a standalone QML module (built to `build/qml/Tui/`, installed to the
Qt QML import path), so the same `.qml` runs under **any** QML host — not just
qorejs. Three hosts, same engine:

- **`qorejs`** — batteries-included (system bindings + JS globals).
- **`qoreml`** — this project's minimal headless runtime: Qt core + QML only,
  no QtGui/QtQuick. The leanest host for terminal/non-visual QML.
- **`qml6`** — Debian's stock `qml-qt6` tool; general-purpose but links QtGui.

```bash
# from the repo root, after `cmake --build build`

# qoreml — no GUI stack, so no QPA platform is needed at all:
./build/qoreml examples/tui/tui-button.qml

# stock qml tool — links QtGui, so on a headless box pick an offscreen platform:
scripts/run-qml.sh examples/tui/tui-button.qml
# (equivalently: QT_QPA_PLATFORM=offscreen qml6 -I build/qml <file>.qml)
```

After `cmake --install` to `/usr` the module is on the default QML import path, and `qml6`
needs no `-I` either.

Two things differ from qorejs as host (apply to both `qoreml` and `qml6`):
- qorejs-only globals don't exist (`exit`, `argv`, `require`,
  `signalToPromise`, `setTimeout`/`setInterval`, `onSignal`, and the
  `new QFile()`-style JS constructors). The **portable** equivalents work in
  every host: `Qt.quit()` / `Qt.exit(code)` to exit (qorejs honours these too),
  and the QtQml `Timer {}` element instead of `setTimeout`.
- The async Qt bindings used declaratively (`Process {}`, `TcpSocket {}`, …)
  live in qorejs's separate `Qore` module (`import Qore`), which only qorejs
  registers — so `tui-process.qml` / `tui-tcp.qml` run under qorejs, not a bare
  QML host.

Almost all bundled TUI examples use the portable idioms and run unchanged under
`qoreml`/`qml6` as well as qorejs. Only five reach into the system and are
therefore qorejs-only: `tui-process` and `tui-tcp` (`import Qore`), `tui-columns`
and `tui-dashboard` (`new QProcess()`/`new QFile()`), and `tui-connections`
(`onSignal`).

| File | What it shows |
|------|--------------|
| `tui-center.qml` | Minimal — centered Label, auto-exit after 3 s. |
| `tui-clock.qml` | Declarative `Timer {}` + property bindings — live clock. |
| `tui-progress.qml` | `Timer {}`-driven animation — progress bar with colored labels. |
| `tui-dashboard.qml` | Deep Hbox/Vbox nesting, two-column system info. |
| `tui-columns.qml` | Multi-column layout with attached properties. |
| `tui-binding.qml` | `Binding {}` — conditional property override (alert toggle). |
| `tui-connections.qml` | `Connections {}` — declarative signal handler, no `.connect()`. |
| `tui-process.qml` | `Process {}` — declarative subprocess with signal handlers. |
| `tui-tcp.qml` | `TcpServer {}` + `TcpSocket {}` — self-contained echo server/client round-trip. |
| `tui-keyecho.qml` | Key echo — displays pressed key name + modifiers (`Key.*`/`Mod.*`), `q` to quit. |
| `tui-focus.qml` | Focus navigation — 3 focusable Items, Tab/Shift-Tab cycling, `activeFocus` binding. |
| `tui-arrow-nav.qml` | Arrow-key directional focus — button grid navigable with ↑↓←→ (nearest neighbour by geometry, no wrap), Tab still cycles; Input owns its arrows so focus stays put until Tab. |
| `tui-menu.qml` | Menu selector — `Repeater {}` with Up/Down highlight, Enter to select. |
| `tui-input-field.qml` | `Input {}` widget — native text input with cursor, placeholder, Backspace/Delete/arrows, Enter to submit. |
| `tui-button.qml` | `Button {}` widget — `[ OK ]` / `[ Cancel ]`, Tab to navigate, Enter/Space to click. |
| `tui-login.qml` | Login form — `Input {}` + `Button {}` combined. Tab cycles user/pass/Login/Quit, Enter advances fields. |
| `tui-todo.qml` | Todo list — `Input {}` + `Button {}` + `Repeater {}` dynamic list. Type a task, Enter or click Add. |
| `tui-dialog.qml` | Confirmation dialog — centered `[ Yes ]` / `[ No ]` buttons with Tab/Enter. |
| `tui-modifier-display.qml` | Modifier display — Ctrl/Shift/Alt badges highlight on each keypress (TTY has no standalone modifier events). |
| `tui-scrollable-list.qml` | Scrollable list — 20-item list with Up/Down/PageUp/PageDown windowing. |
| `tui-list.qml` | `List {}` widget — string list with keyboard navigation, prefix selection indicator, `accepted` signal. |
| `tui-selectionlist.qml` | `SelectionList {}` — several choices, Space toggles the row. |
| `tui-radio.qml` | `RadioSet {}` — one choice of several. |
| `tui-tree.qml` | `Tree {}` — a hierarchy to open and close with the arrows. |
| `tui-settings-form.qml` | `RadioSet {}`, `SelectionList {}` and `Tree {}` in one form. |
| `tui-fuzzy-finder.qml` | Search as you type, with the matches highlighted (`List.highlightRanges`). |
| `tui-progress-2.qml` | `Progress {}` widget — timer-driven bar with `showPercent`, auto-exits at 100%. |
| `tui-dashboard-2.qml` | Combined `List {}` + `Progress {}` — task picker drives progress bar via property binding. |
| `tui-resize.qml` | SIGWINCH handling — columns/rows update live on terminal resize. |
| `tui-spinner.qml` | `Spinner {}` widget — four animated styles (dots/line/box/star) side by side. |
| `tui-table.qml` | `Table {}` widget — multi-column data display with headers, row selection, keyboard navigation. |
| `tui-grid.qml` | `Grid {}` layout — 3-column dashboard with Spinners and Progress bars flowing into rows. |
| `tui-scrollview.qml` | `ScrollView {}` — 40-line log viewer, Up/Down/PgUp/PgDn scrolling with scroll indicator. |
| `tui-canvas.qml` | `Canvas {}` — isolated render region with programmatic drawing (`drawText`) + declarative children. |
| `tui-stack.qml` | `Stack {}` — content switcher (one child at a time via `currentIndex`), tab-style navigation. |
| `tui-settings.qml` | `Checkbox {}` — four toggles (Dark Mode, Notifications, Auto-save, Verbose) with live state display. |
| `tui-borders.qml` | `border`/`borderTitle` properties — dashboard-style titled panels (CPU, Memory, Disk). |
| `tui-popup.qml` | `Popup {}` — modal confirmation dialog: a button opens a centered overlay that dims the background, captures focus and blocks input behind it; Esc/Cancel or click-outside closes it, OK records the choice. |
| `tui-theme.qml` | `Theme {}` — color palette / skins: live swap between built-in palettes (dark/light/nord/dracula/…) via the role cascade (Base/Accent/Focus/Selection/…), plus a scoped subtree with its own `inherit:false` theme. |
| `tui-glyphs.qml` | `Theme {}` glyph layer — swap the chrome characters per role (`borderStyle`/`buttonStyle`/`toggleStyle`/`scrollbarStyle`/`markerStyle`) and toggle `unicode` for the ASCII fallback; b/o/t/s/m cycle presets, u toggles unicode. Width-preserving, so swaps are repaint-only. |
| `tui-skin.qml` | `Skin {}` — another look for a widget, with the same behavior. |
| `tui-compose.qml` | Children inside a widget. |
| `tui-label-wrap.qml` | `Label.wrap` and `lineCount`. |
| `tui-markup.qml` | `Label.markup` — bold, underlined and colored text in one label. |
| `tui-subcell.qml` | `Progress {}` and scroll bars in steps smaller than a character. |
| `tui-logview.qml` | `LogView {}` — the log of the program, live, with a filter. |
| `tui-mouse.qml` | Mouse support — `mouseMode: Screen.Explicit` + per-widget `mouseEnabled`, `onPressed`/`onWheel(ev)` with `TuiMouseEvent` (`button`/`x`/`y`/`wheelDelta`/`accepted`), click-to-focus, scroll wheel on `List`. (`tui-gallery.qml` shows `Screen.Implicit` — mouse on everywhere, no per-widget flags.) |
| `tui-gallery.qml` | Capstone showcase — every widget, layout, and feature across seven tab-switched pages (`Stack`): Labels, Inputs/`TextEdit`, Buttons/`Checkbox`, `List`/`Table`, `Progress`/`Spinner`, layouts/borders/attached props, `ScrollView`/`Canvas`. Mouse + keyboard active throughout. |

### Served to another terminal

`qorejs --serve <file>` on the device, `qorejs --remote-ui <host>` here; see
[`docs/tui/14-remote.md`](../docs/tui/14-remote.md).

| File | What it shows |
|------|--------------|
| `remote-dashboard.qml` | A device dashboard, drawn on the device. In a browser with `qorejs --serve-web remote-dashboard.qml`. |
| `remote-form.qml` | Keys, focus and text input over the wire. |
| `remote-logview.qml` | The log of the device in its own pane. |

### Pure-QML widget set (`TuiQml`)

The widgets above are the C++ "perf skin" (`import Tui`). The same widgets are
also authored entirely in QML — the **default skin** (`import TuiQml`) — built
on the base `Tui` `Item` with no per-widget C++. Both render and behave
identically; these examples exercise the QML skin. See
[`docs/tui/11-theming.md`](../docs/tui/11-theming.md).

| Example | What it shows |
|---------|--------------|
| `tui-qml-widgets.qml` | The QML `Label`/`Hbox`/`Vbox`/`Button` on the Tui core — `mouseMode: Screen.Implicit` + per-button `focus: true` (the toolkit's mouse + tab-order conventions). |
| `tui-qml-gallery.qml` | Capstone for the QML skin — `Label`/`Checkbox`/`Progress`/`Spinner`/`List`/`Table`/`Stack`/`Input`/`TextEdit`, all 100% QML, with Tab navigation, arrows, mouse, and a live `Progress` bar. |
| `tui-qml-text.qml` | QML `Input` + multi-line `TextEdit` — Tab between fields (TextEdit keeps Tab to insert spaces), Enter submits the Input, and the focused widget drives the real terminal cursor (bar in insert mode, block in overwrite via the Insert key). |

### Multi-file TUI applications

| Directory | Usage | What it shows |
|-----------|-------|--------------|
| `tui/live-editor/` | `qorejs examples/tui/live-editor/main.qml [file.qml]` | Split-screen QML editor + live preview. `TextEdit` on the left, `Canvas` preview on the right via `Qt.createQmlObject`. 400ms debounce, Ctrl+S save, Ctrl+C exit. |

### Inline TUI (non-fullscreen)

These examples use `InlineRegion` instead of `Screen` — they own the bottom
N rows of the terminal without alt-screen, and log lines scroll into the
native scrollback above the live region.

| File | What it shows |
|------|--------------|
| `tui-progress-3.qml` | Cargo-style inline progress — multiple parallel tasks with log lines scrolling above live bars. |
| `tui-prompt.qml` | Claude-Code-style interactive prompt — input at the bottom, command history scrolling above. |

---

## Web pages (`Wui`)

`qorejs --serve-web examples/wui/<file>.qml`, then open the address it prints. What each of them
shows is in [`docs/wui/README.md`](../docs/wui/README.md#examples): `hello.qml`, `todo.qml`,
`dashboard.qml`, `hooks.qml`, `cli-admin.qml` (with `admin-tree.js` and `AdminDevice.qml`),
`capabilities.qml`, `field-log.qml` and `device-app.qml`. `poll/`, `settings/`, `terminal/`,
`thermostat/` and `tickets/` are applications of several files; how to start them is at the top of their `app.qml`.

------|--------------|
| `hello.qml` | A counter and a text field. |
| `todo.qml` | A list with `Repeater`. |
| `dashboard.qml` | Live values and a chart; the browser part is `web/dashboard.js`. |
| `hooks.qml` | Client hooks: code that runs in the browser. |
| `cli-admin.qml` | An admin page made from a command tree (`import CliWeb`, `admin-tree.js`, `AdminDevice.qml`). |
| `poll/` | A vote that every browser sees at once: `poll.qml` has the votes, one for all; `app.qml` is what a tab shows. |
| `settings/` | The settings of a device: `settings.qml` checks and saves them, `app.qml` is the form, `Field.qml` a field with its error. |
| `terminal/` | Terminals in a page: `Processes.qml` is a screen made with Tui that also runs in a real terminal; the other terminal has lines of text with colors. |
| `thermostat/` | A device with a wall panel, a page for a phone and a terminal: `thermostat.qml` is the device, with a made-up room; `app.qml` has the faces, `Cellar.qml` is the one for the terminal, made with Tui. |
| `tickets/` | A web application with users and an SQLite database: `tickets.qml` has the data and the rules, one for all tabs; `app.qml`, `TicketList.qml`, `TicketView.qml` and `TicketForm.qml` are what a tab shows. |
| `capabilities.qml` | `Clipboard`, `Notification`, `SoundEffect`, `PositionSource`. |
| `field-log.qml` | Notes with the position of the phone. |
| `device-app.qml` | The page of a device, also offline and over Bluetooth ([device state](../docs/tui/15-device-state.md)). |

---

## Quick reference

```js
var { QNetworkAccessManager, QNetworkRequest, QTcpSocket } = require("qore:network");
var { QDBusInterface } = require("qore:dbus");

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

// D-Bus call
var iface = new QDBusInterface("org.example.Service",
                               "/org/example/Object",
                               "org.example.Interface", "session");
var result = iface.call("SomeMethod", ["arg1", 42]);

// POSIX signals
onSignal("SIGTERM", function () { exit(0); });
onSignal("SIGHUP",  function () { reload(); });

// QSettings — persistent INI config
var s = new QSettings("/etc/myapp/config.ini", QSettings.IniFormat);
s.setValue("server/host", "localhost");
var host = s.value("server/host", "127.0.0.1");
s.sync();

// QStandardPaths — well-known directories
var home   = QStandardPaths.writableLocation(QStandardPaths.HomeLocation);
var cache  = QStandardPaths.writableLocation(QStandardPaths.CacheLocation);
var sh     = QStandardPaths.findExecutable("sh");

// QCryptographicHash — SHA-256 of a file in chunks
var h = new QCryptographicHash(QCryptographicHash.Sha256);
var f = new QFile("/path/to/file");
f.open(QIODevice.ReadOnly);
while (!f.atEnd()) h.addData(f.read(65536));
console.log(h.resultHex());   // one-shot: QCryptographicHash.hashHex(bytes, QCryptographicHash.Md5)

// QTextStream — line-by-line text I/O over a QFile
var f2 = new QFile("/etc/os-release");
f2.open(QIODevice.ReadOnly);
var ts = new QTextStream(f2);
while (!ts.atEnd()) console.log(ts.readLine());

// QSaveFile — atomic config write
var sf = new QSaveFile("/etc/myapp/config.ini");
sf.open(QIODevice.WriteOnly);
var ts2 = new QTextStream(sf);
ts2.write("[server]\nhost=newhost\n");
ts2.flush();
sf.commit();                  // or sf.cancelWriting() to abort without touching the original

// QStorageInfo — disk space
var si = new QStorageInfo("/");
console.log("free:", si.bytesAvailable(), "total:", si.bytesTotal());
var n = si.mountedVolumesCount();
for (var i = 0; i < n; i++) console.log(si.mountedVolume(i).rootPath());

// QTemporaryFile / QTemporaryDir
var tf = new QTemporaryFile();
tf.open();
tf.write(new Uint8Array([1,2,3]).buffer);
tf.close();   // auto-removed on GC (or call tf.remove() explicitly)

var td = new QTemporaryDir();
var path = td.filePath("output.txt");   // /tmp/qorejs-XXXXXX/output.txt
td.remove();  // recursive delete

// ES modules — dynamic import from any script mode (JS/QML/.mjs)
var mod = importModule("./util.mjs");
console.log(mod.greet("qorejs"));

// Static import inside an .mjs main script
//   import { greet } from "./util.mjs";

// Worker — dedicated thread + engine, JSON messaging
var w = new Worker(__dirname + "/task.js");
w.onmessage = function (args) { console.log(args[0]); w.terminate(); exit(0); };
w.postMessage({ input: 42 });
```
