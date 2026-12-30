# qorejs

Qt's QML engine as a script interpreter for embedded Linux, and what grew out of it: user interfaces
in QML for the terminal, for a terminal elsewhere, and for the browser.

**[Try it in your browser](https://denis-berger.github.io/qorejs/)** ·
[Install](#install) · [Documentation](docs/README.md) · [Examples](examples/README.md) ·
[Release notes](docs/release-notes.md)

## Where it comes from

Each step below came from the one before it. They share one small example: the load of a board,
and an LED.

### 1. The script engine is already there

An embedded Linux image with a Qt user interface contains QtQml, and with it a complete JavaScript
engine. Scripts on such a system are still mostly written in Python, which means a second runtime in
the image. qorejs makes the first one usable:

```js
#!/usr/bin/env qorejs
const f = new QFile("/proc/loadavg");
f.open(QIODevice.ReadOnly);
const load = parseFloat(f.readAll().toString());

console.log(QSysInfo.machineHostName(), "load", load);
if (load > 4) {
    const p = new QProcess();
    p.start("logger", ["load is " + load]);
    p.waitForFinished();
}
```

There is no new library to learn: `QFile`, `QProcess`, `QSettings` and the others are the classes of
Qt, with Qt's names, and Qt's documentation is the manual. The interpreter is about 1 MB and links only
Qt Core and Qt Qml. SQL, D-Bus, serial ports, Bluetooth and the rest are plugins, so an image has only
the Qt modules it uses.

[The runtime](docs/qorejs/README.md) · [Which Qt classes](docs/qorejs/05-qt-surface.md) ·
[The REPL](docs/qorejs/08-repl.md)

### 2. QML in the terminal

The engine runs QML as well, and QML does not need a graphical display. It describes a tree of elements
whose properties depend on each other. **Tui** is such a set of elements for the terminal, with layout,
focus, mouse and themes:

```qml
// load.qml
import QtQml
import Tui

Screen {
    id: root
    property real load: 0

    Timer {
        interval: 1000; repeat: true; running: true; triggeredOnStart: true
        onTriggered: {
            const f = new QFile("/proc/loadavg");
            f.open(QIODevice.ReadOnly);
            root.load = parseFloat(f.readAll().toString());
        }
    }

    Vbox {
        padding: 1
        Label { text: QSysInfo.machineHostName() + "  load " + root.load.toFixed(2) }
        Progress { value: root.load / 4; Tui.fillWidth: true }
        Button { text: "Quit"; focus: true; onClicked: Qt.quit() }
    }
}
```

```
$ qorejs load.qml

 cm4  load 0.12
 ██▍░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░
 [ Quit ]
```

[Tui](docs/tui/README.md) · [Its elements](docs/tui/03-widgets.md) ·
[The gallery in your browser](https://denis-berger.github.io/qorejs/#gallery)

### 3. A terminal that knows QML

A board often has no screen, and its user sits elsewhere. The first answer is to send the screen
over the network. The file stays as it is:

```bash
qorejs --serve load.qml             # on the board
qorejs --remote-ui cm4.local:4242   # on the laptop
```

But the terminal at the other end is no longer a dumb one: it has a QML engine too. So it can do the drawing,
and every element can be where it belongs. What has to do with the hardware stays on the board:

```qml
// board.qml
import QtQml

QtObject {
    id: board
    property string name: QSysInfo.machineHostName()
    property real load: 0
    property bool led: false

    property Timer _poll: Timer {
        interval: 1000; repeat: true; running: true; triggeredOnStart: true
        onTriggered: {
            const f = new QFile("/proc/loadavg");
            f.open(QIODevice.ReadOnly);
            board.load = parseFloat(f.readAll().toString());
        }
    }
}
```

The user interface runs where the user is:

```qml
// panel.qml
import Tui
import State

Screen {
    Board { id: board }

    Vbox {
        padding: 1
        Label { text: board.name + "  load " + board.load.toFixed(2) }
        Progress { value: board.load / 4; Tui.fillWidth: true }
        Checkbox { text: "LED"; focus: true; checked: board.led; onToggled: board.setLed(checked) }
    }
}
```

```bash
qorejs --serve-state board.qml                  # on the board
qorejs --remote-state cm4.local:4242 panel.qml  # on the laptop
```

`import State` is the only trace of the network. `Board` is made from what the board says about itself:
properties follow, signals arrive, a method returns a Promise. What starts with `_` stays private.

[The screen over a network](docs/tui/14-remote.md) · [The state over a network](docs/tui/15-device-state.md)

### 4. The same for the browser

The most common remote terminal is a browser. **Wui** is a set of QML elements that mirror those of HTML:
`H1`, `P`, `Button`, `Input`, `Table`, SVG. The page is one more document on the same `board.qml`:

```qml
// page.qml
import Wui
import State

Page {
    title: board.name
    Board { id: board }

    H1 { text: board.name }
    P { text: "load " + board.load.toFixed(2) }
    Meter { value: board.load; max: 4 }
    Button { text: board.led ? "LED off" : "LED on"; onClicked: board.setLed(!board.led) }
}
```

```bash
qorejs --serve-web page.qml --shared-state board.qml     # http://cm4.local:4242/
```

The document runs on the board. The browser gets HTML, then only what changes, and sends back clicks and
input. There is no JavaScript to write and no build step. What only the browser has is
an element as well: `Clipboard`, `Notification`, `SoundEffect`, `PositionSource`.

It works the same on a server: with a database behind it, users who log in, and Apache or nginx in front,
the page of a device becomes a [web application](examples/wui/tickets/app.qml).

[Wui](docs/wui/README.md) · [On a server](docs/wui/deploy.md) ·
[Tickets, with two users side by side](https://denis-berger.github.io/qorejs/#tickets)

### 5. The engine in the browser

Built as WebAssembly, the engine itself runs in the browser. A phone then runs the user interface, and the
board only sends its state, over the network or over Bluetooth LE. The page also opens while the board is off.

The [demo page](https://denis-berger.github.io/qorejs/) is made this way: static files, no server, and
the source of every example beside it, to change and run.

[The WebAssembly page of a device](docs/tui/15-device-state.md#serving-the-webassembly-home) ·
[Bluetooth LE](docs/tui/15-device-state.md#bluetooth-le-link)

### 6. And back to the terminal

A browser can show a terminal, so the screen from step 2 also has a web address:

```bash
qorejs --serve-web load.qml
```

It can be a part of a page, too. The [thermostat](https://denis-berger.github.io/qorejs/#thermostat) has all of it at once:
a panel on the wall, a page for the phone and a terminal in the cellar, on one state.

[Tui in a browser](docs/tui/14-remote.md#in-a-browser) · [`Terminal`, an element for pages](docs/wui/README.md#terminal)

### Who runs what

| Started with | Interface runs on | Drawn by | Over the network goes |
|---|---|---|---|
| `qorejs load.qml` | the board | its own terminal | nothing |
| `--serve`, `--remote-ui` | the board | a terminal elsewhere | the screen, keys |
| `--serve-state`, `--remote-state` | the laptop | its terminal | properties, signals, calls |
| `--serve-web` | the board or a server | a browser | changes to the page, clicks, input |
| `--serve-state`, WebAssembly | the browser | the same browser | properties, signals, calls |

> **Before you open a port:** the `--serve` modes listen on all interfaces, without a login and
> without encryption, until you configure them. Use `127.0.0.1:4242` as the address to try them, and read
> [Security](docs/tui/15-device-state.md#security) before you use them on a network.

## Features

**Scripts**
- JavaScript (`.js`), ES modules (`.mjs`) and QML (`.qml`), one-liners (`-e`), and a
  [REPL](docs/qorejs/08-repl.md) with history, search and completion
- Files, processes, settings, date and time, XML, hashes, [binary data](docs/qorejs/10-binary-data.md)
- `require()`, timers, POSIX signals, `Worker` threads, [Promises from Qt signals](docs/qorejs/07-async.md)
- [Plugins](docs/qorejs/06-qore-namespace.md#optional-plugin-modules): TCP, UDP, TLS and HTTP, HTTP server and
  WebSocket, SQL, D-Bus, serial port, Bluetooth LE, SEGGER RTT
- [Logging](docs/qorejs/14-logging.md) with levels, filters, files and network targets
- [Embedding](docs/qorejs/11-embedding.md) in a Qt application

**Command lines**
- [Command trees](docs/qorejs/15-cli.md): one declaration gives a command line with completion and help,
  a full-screen view and a [web page](docs/wui/cli-web.md)

**Terminal: Tui**
- Flexbox layout, keyboard focus, mouse, [text input](docs/tui/06-text-input.md), lists, tables, trees,
  [dialogs](docs/tui/08-overlays.md)
- [Themes](docs/tui/11-theming.md) and [skins](docs/tui/12-skins.md), and
  [your own elements](docs/tui/10-custom-widgets.md) in QML
- Full screen, or [a few lines](docs/tui/09-inline-mode.md) at the bottom with the output scrolling above
- A QML module of its own: it runs in any QML host, such as the small `qoreml`

**Web: Wui**
- HTML and SVG elements, [routing](docs/wui/README.md#routing), [forms](docs/wui/README.md#forms-the-two-way-idiom),
  and [your own JavaScript](docs/wui/README.md#client-hooks) where a page needs it
- The [first response](docs/wui/README.md#first-paint) already has the content; a reload or a lost connection
  keeps the state
- One document per browser tab, [one state for all](docs/wui/README.md#shared-state), or one page for all viewers

**Remote**
- WebSocket with TLS, telnet, Bluetooth LE
- Users with tokens and [rights for each member](docs/tui/15-device-state.md#per-peer-authorization) of a device
- Devices [find each other](docs/tui/15-device-state.md#discovery) by mDNS

**Not planned:** a sandbox for scripts, npm packages, TypeScript, Qt Quick. The JavaScript is that of Qt's
engine, which has no `async`/`await`: see [Gotchas](docs/qorejs/13-gotchas.md).

## Examples

| | In the browser | |
|---|---|---|
| [`cpuinfo.js`](examples/cpuinfo.js), [`run.js`](examples/run.js) | | read a file, run a program |
| [`sqlite-demo.js`](examples/sqlite-demo.js) | | a database |
| [`bluetooth-scan.js`](examples/bluetooth-scan.js) | | Bluetooth LE devices nearby |
| [`tui-gallery.qml`](examples/tui/tui-gallery.qml) | [open](https://denis-berger.github.io/qorejs/#gallery) | all that Tui has |
| [`tui-dialog.js`](examples/tui-dialog.js) | | a script that asks with a dialog and goes on |
| [`remote-dashboard.qml`](examples/tui/remote-dashboard.qml) | | a device, seen from another terminal |
| [`todo.qml`](examples/wui/todo.qml) | [open](https://denis-berger.github.io/qorejs/#todo) | TodoMVC |
| [`dashboard.qml`](examples/wui/dashboard.qml) | [open](https://denis-berger.github.io/qorejs/#dashboard) | a device dashboard with charts and alarms |
| [`thermostat/`](examples/wui/thermostat/app.qml) | [open](https://denis-berger.github.io/qorejs/#thermostat) | one device, three faces |
| [`tickets/`](examples/wui/tickets/app.qml) | [open](https://denis-berger.github.io/qorejs/#tickets) | a web application with users |
| [`cli-admin.qml`](examples/wui/cli-admin.qml) | [open](https://denis-berger.github.io/qorejs/#cli-admin) | an admin page made from a command tree |
| [`cli-admin.js`](examples/cli-admin.js) | [open](https://denis-berger.github.io/qorejs/#cli) | the same tree as a command line |
| `qorejs -i` | [open](https://denis-berger.github.io/qorejs/#repl) | the prompt for JavaScript |

All of them, with what each one shows: [examples/README.md](examples/README.md).

## Install

Debian 13, Raspberry Pi OS (trixie), or an Ubuntu release with Qt 6.8 or newer:
download the `.deb` for your system from the
[releases page](https://github.com/denis-berger/qorejs/releases), then

```bash
sudo apt install ./qorejs_*_"$(dpkg --print-architecture)".deb
qorejs -e 'console.log(QSysInfo.prettyProductName()); exit(0)'
qorejs -i     # REPL
```

| Package | For |
|---------|-----|
| `amd64` | PC |
| `arm64` | 64-bit Raspberry Pi OS |
| `armhf` | 32-bit Raspberry Pi OS on a Pi 2 or newer. **Not** Pi 1 / Zero / Zero W (ARMv6) |

Go by `dpkg --print-architecture`, not `uname -m`: a 32-bit Raspberry Pi OS often
runs a 64-bit kernel. `--no-install-recommends` leaves out the Qt modules that
only the plugins need (SQL, serial, HTTP server, Bluetooth).

**Buildroot:** `buildroot/` is an external tree with qorejs and the packages Buildroot lacks. See
[Packaging](docs/qorejs/12-buildroot.md#buildroot).

## Build

Needs Qt 6.5+ and `libyoga-dev` (on Debian 13: from `trixie-backports`).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build -j
./build/qorejs examples/hello.js
./build/qorejs examples/tui/tui-gallery.qml
```

How it is made: [Internals](docs/internals/README.md).

## License

[MIT](LICENSE).
