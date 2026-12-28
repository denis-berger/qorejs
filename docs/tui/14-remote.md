# TUI Over a Network — `--serve` / `--remote-ui`

The same `Tui` document that runs on a local terminal can run **across a
network**: the device renders no UI itself but streams its `Screen` to a client
elsewhere, which draws it on *its* terminal and forwards keystrokes back. One
QML file, no code changes.

```bash
# on the device (e.g. an RPi CM4 on the LAN):
qorejs --serve app.qml                 # listen on 0.0.0.0:4242, no local UI

# from your laptop:
qorejs --remote-ui device-host:4242    # render app.qml here, drive it here
```

Streaming the screen is one of two remote seams. To stream device **state**
instead and render locally — one QML document, proxies generated at connect time
— see [Device state over a network](15-device-state.md).

`app.qml` is any `Screen`-rooted document. Run it locally with the same file and
no flags — `qorejs app.qml` — the seam is purely in how the terminal I/O is
wired, not in the document.

## How it works

The transport is one connection carrying a tiny length-prefixed control protocol
(`[type:u8][len:u32 BE][payload]`): rendered ANSI flows device→client, and framed
**keystrokes** (`0x01`), **resize** (`0x02`), and an initial **handshake**
(`0x03`, the client's `cols`/`rows`/color tier) flow client→device.

### Two transports

| Address | Transport | Control channel | TLS | Auth |
|---|---|---|---|---|
| `host:port` (default) | WebSocket at `/screen` | yes | yes (`wss`) | yes |
| `ws://host:port` | same, explicit | yes | yes | yes |
| `wss://host:port` | same, TLS required | yes | yes | yes |
| `tcp://host:port` | raw TCP (the lean original) | no | no | no |

On the WebSocket transport a **binary** message carries tty bytes and a **text**
message carries JSON control (the log channel below). The frames above are
byte-identical on both transports — `StreamTty` wraps any `QIODevice`, so the
terminal layer never learns which one it is on.

Pick `tcp://` when the peer must not depend on the `Qore.HttpServer` plugin;
pick the default for anything that leaves the box.

- `--serve` hands each accepted socket to a `Screen` as its `ttyDevice`; the
  `Screen` wraps it in a `StreamTty` and renders out over the wire instead of to
  fd 1.
- On `tcp://` a **stock telnet client** works too (`telnet host port`,
  `nc host port`): the first byte the peer sends (`IAC`, or a key), or a
  second of silence, picks the telnet wrapper — echo/line mode off, window size via NAWS,
  colour tier via TTYPE (`xterm-256color` gets 256 colours, any other name 16). A
  qorejs `--remote-ui` peer on the same port is told apart by its handshake, also
  when that comes later than a second. To skip the guess, a host sets
  `ttyProtocol: "telnet"` or `"stream"` beside `ttyDevice`; over `ws://` it is always
  the stream.
- A second handshake on the same connection is from a client that lost what it had: it is sent
  everything again. [`Terminal`](../wui/README.md#terminal) of Wui does that after a reload of its page.
- The size a client names is used up to 1000 columns and 500 rows.
- `--remote-ui` grabs the *local* terminal (raw mode, alt-screen, SIGWINCH, and
  crash-safe restore) via `LocalTerminal`, sends the handshake, mirrors the
  device's ANSI verbatim, and forwards local input.

The device host **stays up across sessions**: a client that quits (or drops)
tears down only its `Screen`; the host waits for the next client. See
[`plans/011-tui-terminal-abstraction.md`](../../plans/011-tui-terminal-abstraction.md)
§7 for the protocol detail.

## Sessions are isolated

Each connection gets its own [`Session`](../qorejs/07-async.md#session) — an
isolated `QQmlEngine` on the host's thread — so two clients running the same
document do **not** share globals, the `require` cache, or singletons. State one
operator creates is invisible to the other.

Two consequences of "same thread, different engines":

- **Synchronous work in one session stalls every session.** All sessions share
  one event loop. `Process` and network I/O are async and fine; a `Sql` query is
  synchronous — push heavy work to a `Worker`.
- **There is a cap** (16 live sessions by default, `QOREJS_MAX_SESSIONS` to
  change it). Over the cap the host prints `refusing connection: …` and closes
  the socket rather than serving a broken session.

## In a browser

```bash
qorejs --serve-web app.qml                    # the same Screen, at http://device-host:4242/
```

The screen is in a page of its own, in a terminal as large as the window. Nothing has to be installed
where the browser runs. It is the server of [Wui](../wui/README.md#running), so all that is said there
applies: a [login](15-device-state.md#browser-login), https, a [web server in front](../wui/deploy.md),
a session that survives a reload or a lost connection, `--shared-state` for what all of them have in
common. What the browser's terminal can do and how to select text in it: [`Terminal`](../wui/README.md#terminal).

- **It ends** with the signal `done()`, with `Qt.quit()` or `Qt.exit()`, and if the screen has no
  `done()` with Ctrl+C. That ends this one session. The page says so, and a reload starts the screen again.
- **`property string principal`** in the screen gets the name of who has logged in.
- Not with `--broadcast`: each browser has a size of its own. `QOREJS_SERVE_DOCS` and the log channel are
  for `--serve` only.
- The browser keeps some keys for itself, such as Ctrl+W, Ctrl+T and Ctrl+N.

## Writing a servable Screen

With `--serve`, `Qt.quit()` in a `Screen` ends nothing: the host goes on, and so does the session,
with a warning. (`exit()` is not even installed in a session engine: one client must not end
the host of the others.) Signal completion instead and let the host tear the
session down. A `Screen` served this way typically declares a `done()` signal and
emits it on its quit key:

```qml
Screen {
    id: root
    signal done()
    onKeyPressed: (key, text) => { if (text === "q") root.done() }
    onInterrupted: root.done()          // Ctrl-C arrives as a signal, not a kill
    // ...
}
```

To make one file work **both** served and standalone, branch on `ttyDevice`
(non-null only when a host injected a socket):

```qml
function quit() {
    if (ttyDevice) root.done()          // served: let the host tear us down
    else Qt.exit(0)                     // local: end the single process
}
```

Two complete dual-mode examples, both servable and runnable locally:

- [`examples/tui/remote-dashboard.qml`](../../examples/tui/remote-dashboard.qml)
  — a live device dashboard (CPU arch, kernel, memory, load, uptime from `/proc`
  + `QSysInfo`). Read-only: nothing to focus, so it exercises rendering and
  resize.
- [`examples/tui/remote-form.qml`](../../examples/tui/remote-form.qml) — a
  settings form: two `Input`s, a `Checkbox`, a `SelectionList` and two
  `Button`s. This is the one that exercises **input** over the wire — typing,
  Tab/Shift-Tab focus movement, arrows, the readline chords (Ctrl-W, Ctrl-U) and
  Enter/Space on a button. Esc ends the session (a focused `Input` would eat a
  `q`). Driven end-to-end by `tests/tui/test-serve-form.sh`.

> **`focus: true` means "in the focus ring" (focusable), not "focused now"** —
> that is `activeFocus`, granted to the first focusable item at startup. A widget
> without `focus: true` is unreachable by Tab, which is the usual reason a served
> form feels dead.

## Addresses

```bash
qorejs --serve app.qml                        # 0.0.0.0:4242 (default), ws
qorejs --serve app.qml 127.0.0.1:9000         # explicit bind + port
qorejs --serve app.qml 0.0.0.0:0              # ephemeral port (printed on startup)
qorejs --serve app.qml tcp://0.0.0.0:4242     # lean raw-TCP transport
qorejs --remote-ui host:4242
qorejs --remote-ui tcp://host:4242
qorejs --remote-ui wss://host:4242
qorejs --serve app.qml "[::1]:4242"           # IPv6, in brackets on both sides
qorejs --remote-ui mdns:cm4                   # the --serve host announced as "cm4 (screen)"
```

A host bound to a wildcard address announces itself on the LAN (see
`QOREJS_MDNS` below); `qorejs --discover` lists what is announced and
`mdns:<name>` connects by name — see [Discovery](15-device-state.md#discovery).

An address without a scheme is `ws` — or `wss` for a client that has
`QOREJS_TLS_CA` or `QOREJS_TLS_INSECURE` set, so a configured trust is never
bypassed by a plain link. An explicit scheme wins.

## Encryption, authentication, logs

Every knob is an environment variable — on the **host** unless noted.

| Variable | Effect |
|---|---|
| `QOREJS_TLS_CERT`, `QOREJS_TLS_KEY` | PEM cert + key; the host binds TLS and the address becomes `wss`. Only one of the two set refuses to start (`QOREJS_TLS_KEY_ALGO`, default `rsa`, and `QOREJS_TLS_PASS` for an encrypted key) |
| `QOREJS_REMOTE_TOKEN` | shared secret. The host refuses any upgrade without `Authorization: Bearer <token>`; a client with the same variable set sends it. Refused peers never reach a `Session` |
| `QOREJS_REMOTE_TOKENS`, `QOREJS_REMOTE_ACL` | several peers, each with a name and a credential of its own, as `principal:credential,...` or a JSON file; the same as for [device state](15-device-state.md#security) |
| `QOREJS_SERVE_DOCS` | another document for some of them: `principal:path.qml,...`. `doc` in the JSON file of `QOREJS_REMOTE_ACL` says the same and wins. Everybody else gets the document of the command line. All of them are loaded once at start, so a wrong path shows there |
| `QOREJS_ALLOW_ORIGIN` | comma-separated allow-list for browser peers. Always on, even unset: a *foreign* `Origin` is refused unless a token is in force (a browser cannot forge a bearer header) — only the host's own page addressed by IP literal, `localhost` or its own `<hostname>.local` passes, since DNS rebinding can forge a matching `Host` for any other name. When set, listed origins pass too, and a *missing* `Origin` is refused unless a token is also in force. A qorejs client sends no `Origin`. A browser authenticates by session cookie on the `--serve-state` port (see [Browser login](15-device-state.md#browser-login)) |
| `QOREJS_MDNS` / `QOREJS_MDNS_NAME` | announce the host on the LAN as `_qorejs._tcp` through Avahi (mDNS/DNS-SD; system D-Bus, the `Qore.DBus` plugin), TXT `mode=` and `scheme=`. Unset: announced when bound to a wildcard address (`0.0.0.0`, `::`), never for a specific or loopback one; `0` never; `1` always. Instance name `<hostname> (<mode>)` unless `QOREJS_MDNS_NAME`; Avahi renames on a collision (`… #2`). No plugin or no Avahi costs one log line; an Avahi that starts later or restarts gets the entry (again). A specific bind is announced on its own interface only. See [Discovery](15-device-state.md#discovery) |
| `QOREJS_QR` | `--serve-state` / `--serve-web`: at start, print the page address as a QR code (Unicode half blocks) for a phone camera — the bound address, or on a wildcard bind one code per up interface with an IPv4 address (`Qore.Network`; eth0 and wlan0 each get one), else `<hostname>.local`. `0` off; `inverse` light ink for a dark terminal. Encoder: `lib/qr.js` |
| `QOREJS_TLS_INSECURE=1` *(client)* | accept any server certificate — for a self-signed device |
| `QOREJS_TLS_CA` *(client)* | PEM bundle that **replaces** the system trust anchors (pinning). An unreadable file leaves the trust set empty — the handshake fails rather than falling back |
| `QOREJS_CONNECT_TIMEOUT` *(client)* | ms to wait for the host before giving up (default 3000) |
| `QOREJS_SERVE_LOG=1` | ship the host's log records to subscribed clients (see below) |
| `QOREJS_REMOTE_LOG` *(client)* | subscribe at this level (`dbg`/`inf`/`wrn`/`err`/`off`); filtering happens at the host, so a muted channel costs no bandwidth |
| `QOREJS_REMOTE_LOG_FILE` *(client)* | write the received records to a file — the client owns an alt-screen, so they cannot go to stderr |
| `QOREJS_REMOTE_LOG_PREFIX` *(client)* | category prefix for injected records (default `dev.`) |

### The log channel

With `QOREJS_SERVE_LOG=1` the host's log records ride the same WebSocket as
TEXT frames, and the client injects them into its own `Log` (so they reach
`Log.history()`, a `LogView`, any backend) under the `dev.` prefix. The host
never ships its own narration, and a client's `logfilter` can only narrow what
it receives — it cannot re-enable what the host muted.

**A subscriber gets its own session's records only.** `LogCore` is process-global
while a `--serve` host runs one engine per client, so the host attributes every
record: it calls `Log.trackOrigins(true)` at startup — **unconditionally, not
only when this channel is on** — names each session `s1`, `s2`, …, and narrows
that peer's backend to its own. A peer's `logfilter` cannot widen that: the
origin is the host's containment decision, not part of the subscription.

> **Two limits, both lossy rather than leaky.** Attribution is scoped by the
> event being delivered, plus explicit scopes for the host's direct calls into a
> session and for reads off the session's `ttyDevice` (which is the host's own
> socket — that is what attributes a key handler's records). A record emitted
> during an event delivered to some *other* host-owned object is still attributed
> to the host and therefore **dropped** from the peer's stream. And a session's
> records still pass through the host's own ring and stderr chain
> (`Log.history()` on the host shows every tenant). Keep pairing the channel with
> `QOREJS_REMOTE_TOKEN`.

### A log pane on screen

To see the log **in the TUI** rather than on the wire, put a `LogView` in the
served document: the `--remote-ui` client is a plain ANSI renderer with no local
widget tree, so the pane has to be drawn server-side.

```qml
import Tui
import LogView
Screen {
    Vbox {
        Label { text: "app" }
        LogView { Tui.fillHeight: true }    // own client only, by default
    }
    Component.onCompleted: Log.muteChain(true)   // stderr corrupts the alt-screen
}
```

This needs **no environment variable** — `QOREJS_SERVE_LOG` governs the wire
channel only. The pane scopes itself through `LogView.originFilter`, which
defaults to `Log.origin`; because the host always tracks origins, that is this
client's session and no other's. Complete example:
`examples/tui/remote-logview.qml`.

### Ctrl-C is the document's job

A **local** `Screen` exits the process on Ctrl-C. A **served** one does not — it
does not own the controlling terminal, and one client must never be able to kill
the server for everyone. Handle `onInterrupted` (emit `done`) to end the session;
if the document declares no `done()` signal at all, the host falls back to
tearing the session down on `interrupted`.

## Security

> **Nothing is encrypted or authenticated until you set the knobs above.** The
> defaults are a plain `ws://` bind with no token.

- Binding `0.0.0.0` exposes the endpoint on every interface — **anyone who can
  reach the port can drive the UI** unless `QOREJS_REMOTE_TOKEN` is set. Bind
  `127.0.0.1` (and tunnel over SSH) when you want neither.
- The served document runs with the **full qorejs API** — `Process`, `Fs`,
  network, etc. Serving a `Screen` is serving code execution to whoever connects.
  A token limits *who*; it does not limit *what*.
- `tcp://` has no TLS and no auth by construction — the gate lives on the
  WebSocket upgrade, and raw TCP has none. Use it on a loopback or a trusted
  link only. A host with a credential configured (`QOREJS_REMOTE_TOKEN`,
  `_TOKENS`, `_ACL`) refuses to start on it.
- A token is a bearer credential: send it over `wss://`, or an observer on the
  path can lift it and reuse it.

## Under the hood / reference

[`examples/remote-screen.js`](../../examples/remote-screen.js) implements the
same serve loop in plain JS (a self-contained loopback demo) — read it to see
the socket/`ttyDevice`/frame wiring the `--serve` flag now bakes in.
