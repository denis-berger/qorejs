# Release notes

## 0.15.2

Corrections, most of them for Qt 6.12. The test suite now also runs on the newest Qt, once a week.

### New

- `cli.runTui(core, { ttyDevice })`: the prompt on another terminal, such as the `Terminal` of a web page or
  a socket.
- The [demo page](https://denis-berger.github.io/qorejs/) has a command line and the REPL.

### Fixed

- With Qt 6.12: a script that ended with an open socket or RTT session could crash, or a handler of it was
  still called.
- With Qt 6.12: a `.mjs` that throws something that is no `Error`, such as `throw "a string"`, ended with exit
  code 0 and without a message. `importModule()` of it did not throw.
- With Qt 6.12: `HttpServer` answered nothing more on a connection after a `HEAD` request.
- Tui: `ttyProtocol` of a `Screen` is `"auto"` by default, as documented. A device that names its protocol
  itself, such as the `Terminal` of Wui, was taken for telnet when nothing came from it for a second.
- REPL: no candidates after `x().foo.`. They were the members of a global `foo`.
- `Log`: a callback backend that throws is a warning in the log. It was told on stderr only.

## 0.15.1

0.15.0 with corrections in the documentation, and `examples/cpuinfo.js` counts the CPUs of a 64-bit
Raspberry Pi. Nothing changed for scripts.

## 0.15.0

Wui is no longer only for the page of a device: it can be a web application behind Apache or nginx, with the
login of that server and one state for all users. A terminal can be a part of a page, and a screen
made for the terminal opens in a browser. And there is a page to try all this without an installation:
<https://denis-berger.github.io/qorejs/>.

Two small changes can break a script, see [below](#changes-that-can-break-a-script).

### New

**Web applications**

- `--serve-web` and `--serve-state` behind Apache or nginx: `QOREJS_PUBLIC_URL` is the address
  browsers use, `QOREJS_TRUSTED_PROXY` the web server whose `X-Forwarded-For` tells who the visitor
  is. With configuration for Apache, nginx and systemd: [Behind Apache or nginx](wui/deploy.md).
- `--serve-web` with the login of that web server (OpenID Connect, LDAP, Kerberos, a password file):
  `QOREJS_PROXY_USER_HEADER` names the header with the user, who becomes `Page.principal`. See
  [Login by the web server](wui/deploy.md#login-by-the-web-server).
- `--serve-web app.qml --shared-state tickets.qml`: one instance of a document for all browser tabs,
  for a database or for hardware only one can open. A change made in one tab shows in the others.
  The first page a tab gets has the data, also what comes from calls.
  See [Shared state](wui/README.md#shared-state).
- `import State`: the new name of the module that `--device` and `--remote-state` make.
  `import Device` goes on working.

**Terminal in the browser**

- `qorejs --serve-web screen.qml` serves a Tui `Screen` to browsers, in a page of its own, with the login,
  https and limits of `--serve-web`. See [In a browser](tui/14-remote.md#in-a-browser).
- `Terminal`, a Wui element: a terminal in the page. A Tui `Screen` draws on it
  (`ttyDevice: term.device`), or it shows other text with escape sequences, such as a serial port.
  See [Terminal](wui/README.md#terminal).

**Examples** in `examples/wui/`

- `tickets/`: a web application with users and an SQLite database, in five short files.
- `poll/`: the smallest application with a shared state.
- `thermostat/`: a device with a wall panel, a page for a phone and a terminal.
- `settings/`: a form for the settings of a device.
- `terminal/`: a list of processes made with Tui, and a log with colors.
- `cli-admin.qml`, and `examples/cli-admin.js`, run without the `Sql` plugin, too: the users are in
  memory then.

**JavaScript**

- `Session.setGlobal(name, value)` gives a session a global variable. Its signal `quitRequested(code)`
  tells that the session called `Qt.quit()` or `Qt.exit()`. `rootHas(url, property)` tells what kind of
  document a file is without running it, and `rootDir` is where `require("./x")` in the session looks.

### Fixed

- Tui: a client that sends a second handshake on the same connection gets everything again. It got
  nothing if size and colors were the same.
- Tui: a render that changes nothing sends nothing. It sent 10 bytes each time.
- `HttpServer`: a refused WebSocket upgrade left its connection open. nginx in between passed the
  refusal on only after its timeout.
- `HttpServer`: of a header that came several times, `req.headers` had only the last. It now has all
  of them in one value, separated by commas (`cookie`: by semicolons), as `requestHeaders()` of a
  socket does.
- `Qore.Sql`: an empty string that came out of `JSON.parse()`, as every text a browser tab sends to the
  shared state, was stored as `NULL`.

### Changes that can break a script

- `qorejs --serve`: `Qt.quit()` and `Qt.exit()` in a served `Screen` end its session. They did nothing but
  warn. A screen needs no signal `done()` for that any more, and one that quits by itself after a while now
  does so when it is served, too.
- `QOREJS_PROXY_DUMP` writes the files to `State/`. It was `Device/`.

## 0.14.0

D-Bus gets what a script needed to talk to a desktop and to serve others: types for values in a
variant, a timeout, the sender of a call, signals of its own. And a list in the TUI keeps what
was typed into its rows.

Three small changes can break a script, see
[below](#changes-that-can-break-a-script).

### New

**D-Bus** ([docs](qorejs/06-qore-namespace.md#qoredbus))

- `new QDBusVariant(value, type)`, in QML `new DBusVariant(value, type)`, gives a value inside a
  variant its type, as the hints of a desktop notification need it. See
  [Values inside a variant](qorejs/06-qore-namespace.md#values-inside-a-variant) and
  `examples/dbus-notify.js`.
- Arrays and objects inside a variant can be sent in a call with a signature, too. `ay` takes a
  typed array (`Uint8Array`).
- `QDBusInterface`: `setTimeout(ms)` limits how long a call may take (it was always 25 s), and
  `setInteractiveAuthorizationAllowed(true)` lets polkit ask for a password.
- An exported object sees who calls: `obj.message().service()`. Signal callbacks get the message as
  a third argument. See [Who is asking](qorejs/06-qore-namespace.md#who-is-asking).
- An exported object can send signals: `signals: { Alarm: "su" }` in the descriptor, then
  `obj.emitSignal("Alarm", ["too hot", 90])`. See
  [Signals of its own](qorejs/06-qore-namespace.md#signals-of-its-own).

**TUI**

- `Repeater` takes an array, with `keyField`, `modelData` and `index` as the one of Wui: a row keeps
  its text, cursor and focus when others come, go or move. See
  [the docs](tui/03-widgets.md#repeater). A number still makes all rows anew.

### Fixed

- `QDBusInterface.callAsync()` with a dot in the method name ended the process.
- `Repeater`: `required property` in a delegate. In the TUI `index` was 0 in every row; in Wui
  `modelData` did not work with a type, as `required property string modelData`.

### Changes that can break a script

- `Qore.DBus`: a whole number inside a variant is sent as `i` also in a call with a signature, in
  answers and in properties. It was `d` there. For a `d`, use `new QDBusVariant(1, "d")`.
- TUI `Repeater`: `model` is no `int` any more. `undefined` gives no rows; it was ignored, with a
  warning.
- TUI `Repeater`: a property `index` or `modelData` that a delegate declares itself is set.

## 0.13.0

Three themes: a complete review of the code with several hundred fixes, web pages that
survive a missing network or a missing device, and Bluetooth LE in both directions.

**Read [Changes that can break a script](#changes-that-can-break-a-script-1) before you update.**

### Security

Update if you use one of these:

- **`Crypto`** used a predictable generator. `--serve-web` made its session ids and its cookie
  key with it. It now uses the random numbers of the operating system.
- **`QOREJS_REMOTE_TOKENS` / `QOREJS_REMOTE_ACL`** without a usable entry (a typo in the file)
  served the app to everyone. All serve hosts now refuse to start.
- **`_authorize`** was not asked about members that no `_acl` rule names, so a document with
  only that hook was open.
- **`--remote-state`**: a hostile device could run QML code on the client.
- **`HttpServer.setWebSocketAuth()`**: a hook that threw something other than an `Error`,
  returned a Promise or forgot its `return` let the peer in.
- **`Fs.removeTree("")`**, also with `undefined`, removed everything in the working directory.
- **`qorejs/cli`**: `import` could run a stored value as a command, and `remove <index>` could
  hit a row of another node.
- **Memory**: a peer that sent without end or stopped reading could use up the memory of a
  serve host, an `HttpServer` or a listening `NetworkBackend`.

### New

**Web (`Wui`)**
- The first paint comes from the server, then the page connects (`--no-ssr` turns it off).
- `Router.perViewer`: with `--broadcast`, each viewer has a location of its own.
- `Dialog`, SVG elements, `Details`, `Progress`, `Meter`, `Fieldset` and more HTML elements.
- Elements for what only the browser can do: `Clipboard`, `Notification`, `SoundEffect`,
  `PositionSource`.
- `--serve-web --device`: a local back end for `import Device`.
- The engine also runs in the browser (WebAssembly): a page served by the device keeps
  working while the device is away.

**Finding and reaching a device**
- Serve hosts announce themselves over mDNS; `qorejs --discover` lists them, and `mdns:<name>`
  is an address for the clients.
- The address of the page is printed as a QR code at the start.
- `qorejs-ca` makes a private CA and certificates for your devices.
- `--serve-state --ble`: device state over Bluetooth LE, without a network.
- `--serve tcp://` also takes a plain `telnet` client.

**Bluetooth and D-Bus**
- `LEAdvertisement` (also LE Coded), `GattServer` and `PairingAgent`, in QML and JS.
- `QDBusInterface.call()` and `callAsync()` take a signature for typed arguments. Exported
  objects have properties, delayed replies and an `ObjectManager`.

**Runtime**
- `importPaths()`, and `require("qorejs/<name>")` for the modules installed with qorejs.
- A `Worker` runs on a thread of its own (it froze the main one), has `onerror`, and knows `Sys`,
  `Fs`, `Crypto`, `Bytes`, `Mime` and `Log`.
- `HttpServer`: `setKeepAliveTimeout()`, ETags, precompressed files.
- `Log`: records have `seq`, and `Log.history(from)` returns only the newer ones. A
  `NetworkBackend` keeps up to 1 MB while its collector is away.
- `qorejs/cli`: quoted values, verbs that return a promise, forms that scroll. New documentation:
  [Command trees](qorejs/15-cli.md).

**Terminal (`Tui`)**
- Characters from U+1000 up can be typed: the euro sign, Chinese, Japanese, emoji.
- `Label` spans wrap. `forceActiveFocus()`, `atYEnd`.

**Packages**
- Debian packages for amd64, arm64 and armhf.
- `buildroot/` is an external tree, with the packages Buildroot lacks.
- The logging library builds on its own: `find_package(QoreLog)`.

### Changes that can break a script

**Runtime and `Qt` classes**
- `import Qore.LogNet` is gone: use `import Log.Net`. `require("qore:lognet")` still works.
- A script or module that throws something other than an `Error` ends with exit code 1. One that
  only *returns* an `Error` as its last value ends with 0.
- `importModule()` of a file that was already loaded with `require()` throws a `TypeError`. It
  crashed.
- `signalToPromise()` rejects for a signal that does not exist.
- `Component.onDestruction` runs at exit, as under `qoreml`.
- `write()`, `post()`, hashes and keys take bytes or text, anything else throws a `TypeError`. So
  does binding an array, object or function in SQL, or a placeholder the statement does not have.
- A timer interval outside 0 to 2147483647 ms and a port out of range throw a `RangeError`.
- `new QSettings("Org", "App")` means organization and application, as in Qt.
- `QML_IMPORT_PATH` is searched from the first entry to the last, as in Qt.
- `deepEqual` in `qorejs/test` is strict.

**`HttpServer`, `WebSocket` and serve hosts**
- A `setWebSocketAuth()` hook accepts with `true` only. No return value used to accept.
- Request bodies and WebSocket messages over 32 MiB are refused. The serve hosts allow 64 KiB and
  4 MiB, and drop a peer with more than 8 MiB unread (`QOREJS_MAX_MESSAGE`, `QOREJS_MAX_BACKLOG`).
- An idle connection is closed after 60 s: `setKeepAliveTimeout(seconds)`, -1 for no limit.
- An array returned by a route is sent as JSON.
- Static files: 404 instead of 403 outside the root, 405 for methods other than GET and HEAD.
- An accepted TCP connection keeps the script running until it is closed.
- These refuse to start: only one of `QOREJS_TLS_CERT` and `QOREJS_TLS_KEY`, and `--serve tcp://`
  with `QOREJS_REMOTE_TOKEN`.

**D-Bus, serial, J-Link**
- `call(method, [null])` and an invalid method name throw a `TypeError`.
- Only `session` and `system` are bus names.
- A call or property write with types other than declared is answered with `InvalidArgs`.
- A serial device that is lost reports `ResourceError` and closes the port.
- `RttSession.open()` fails for a serial number that is not connected and for an unknown
  interface or speed. It took any probe.

**`Fs` and `Log`**
- `list()`, `glob()` and `walk()` are case-sensitive and also return devices, pipes and broken
  links.
- `copyTree()` keeps links and permissions. `removeTree()` refuses a link or a file.
- With several log rules for a category, the last match wins.
- A wrong level, mode, format, transport or port throws a `TypeError`.
- Lines in log files begin with the date.

**`Wui`**
- A write the control could not have made (`readOnly`, an option that does not exist, text over
  `maxLength`) is dropped.
- A `Select` whose value matches no option is blank.
- `logout()` rejects when the device did not confirm it.

**`Tui`**
- `padding` is added to a `border`. If you had both only to stay clear of the border, remove the
  `padding`. In widgets, both move the content inside.
- The scroll bar of a `ScrollView` has a column of its own.
- `ev.x` and `ev.y` inside a `ScrollView` count in its content.
- A modal `Popup` keeps all keys, clicks and the focus. Only `keyPressed` of the `Screen` still
  sees every key.
- What is hidden gets no keys. To take the focus back, use `forceActiveFocus()`.
- `Key.Up` and the other special keys have the numbers of `Qt.Key_Up` and so on. The names stay.
- A script's own `onSignal("SIGTERM", …)` stays in charge while a screen is open, so it has to
  end the script itself.
- `RadioSet.changed()` comes only for changes by the user.
- Only the left mouse button presses a widget.

**`qorejs/cli`**
- A value with blanks needs quotes: `add name="My Host"`. Words without a meaning are errors, they
  used to be ignored.
- An index counts only in the last `print` or `find` of the same node.
- Numbers have to be complete: `mtu=12abc` is an error, not 12.
- Ctrl-C drops a half-typed line, and ends the session only on an empty one. The REPL does the
  same.

### Known limits

- Qt 6.5 or later. Developed with Qt 6.8, also tested with 6.11 and 6.12.
- `Qore.DBus`: a value inside a variant (`v`) cannot be given a type, calls have no timeout, and
  an exported method does not see its caller.
- Bluetooth: some versions of BlueZ need a patch for a fast reconnect with Android, see
  [plan 027](../plans/027-wui-local-home.md).
