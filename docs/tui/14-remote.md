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

The transport is one TCP connection carrying a tiny length-prefixed control
protocol (`[type:u8][len:u32 BE][payload]`): rendered ANSI flows device→client,
and framed **keystrokes** (`0x01`), **resize** (`0x02`), and an initial
**handshake** (`0x03`, the client's `cols`/`rows`/color tier) flow client→device.

- `--serve` hands each accepted socket to a `Screen` as its `ttyDevice`; the
  `Screen` wraps it in a `StreamTty` and renders out over the wire instead of to
  fd 1.
- `--remote-ui` grabs the *local* terminal (raw mode, alt-screen, SIGWINCH, and
  crash-safe restore) via `LocalTerminal`, sends the handshake, mirrors the
  device's ANSI verbatim, and forwards local input.

The device host **stays up across sessions**: a client that quits (or drops)
tears down only its `Screen`; the host waits for the next client. See
[`plans/tui-terminal-abstraction.md`](../../plans/tui-terminal-abstraction.md)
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

## Writing a servable Screen

A served `Screen` must not call `Qt.quit()` to end a session — that ends the
whole `--serve` host process. (`exit()` is not even installed in a session
engine, for the same reason.) Signal completion instead and let the host tear the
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

[`examples/tui/remote-dashboard.qml`](../../examples/tui/remote-dashboard.qml) is
a complete dual-mode example — a live device dashboard (CPU arch, kernel,
memory, load, uptime from `/proc` + `QSysInfo`) meant to be served, but runnable
locally too.

## Addresses

```bash
qorejs --serve app.qml                  # 0.0.0.0:4242 (default)
qorejs --serve app.qml 127.0.0.1:9000   # explicit bind + port
qorejs --serve app.qml 0.0.0.0:0        # ephemeral port (printed on startup)
qorejs --remote-ui host:4242
```

### Ctrl-C is the document's job

A **local** `Screen` exits the process on Ctrl-C. A **served** one does not — it
does not own the controlling terminal, and one client must never be able to kill
the server for everyone. Handle `onInterrupted` (emit `done`) to end the session;
if the document declares no `done()` signal at all, the host falls back to
tearing the session down on `interrupted`.

## Security

> **`--serve` has no authentication and no transport encryption.** The control
> channel is plain TCP.

- Binding `0.0.0.0` exposes the endpoint on every interface — **anyone who can
  reach the port can drive the UI.** Bind `127.0.0.1` (and tunnel over SSH) when
  you don't want that.
- The served document runs with the **full qorejs API** — `Process`, `Fs`,
  network, etc. Serving a `Screen` is serving code execution to whoever connects.
  Only expose it on trusted networks.
- There is no TLS on this channel yet. For an encrypted/authenticated remote
  UI, the WebSocket rung (`Qore.HttpServer` `listenTls` + upgrade verifier) is
  the intended path — see [`plans/tui-remote.md`](../../plans/tui-remote.md).

## Under the hood / reference

[`examples/remote-screen.js`](../../examples/remote-screen.js) implements the
same serve loop in plain JS (a self-contained loopback demo) — read it to see
the socket/`ttyDevice`/frame wiring the `--serve` flag now bakes in.
