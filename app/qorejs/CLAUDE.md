# app/qorejs — executable, modes, hosts

`console.log` → stderr by default (quirk #8); `main.cpp`'s handler routes
debug/info → stdout, warn/error → stderr.

## Remote modes

Two seams, each a pair; all four are qrc-embedded host docs loaded by
`remote-mode.cpp`; network lives in the dlopen'd plugins.

```
qorejs --serve <app.qml> [[ws://|tcp://]host:port]   # SCREEN seam: serve a Screen
qorejs --remote-ui [[ws://|wss://|tcp://]host:port]  #   render a remote Screen locally
qorejs --serve-state <device.qml> [host:port] [--web-root <dir>] [--ble[=hciN]] [--ble-phy=<phy>]
                                             # STATE seam: device state (ws) + browser UI same port;
                                             #   --ble: also over GATT (ble-seam.js, needs _TOKENS/_ACL);
                                             #   --ble-phy=1m|2m|coded[/s2|/s8]|2m,1m: LE Set PHY per link
                                             #   (bt.LePhy, raw HCI, CAP_NET_RAW; QOREJS_BLE_PHY)
qorejs --remote-state <host:port> <app.qml>  #   run app.qml against a remote device
qorejs --discover [seconds]                  # list hosts announced over mDNS (_qorejs._tcp);
                                             #   both client modes take mdns:<name> as address
qorejs --serve-web <app.qml> [host:port] [--web-root <dir>] [--device|--shared-state <doc.qml>] [--broadcast] [--no-ssr]
                                             # WUI: `import Wui` doc rendered by browsers, one
                                             #   Session per tab (resumable QOREJS_WEB_GRACE s) or
                                             #   one shared; pages server-rendered + hydrated
```

Rules (`plans/009-tui-remote.md`, `plans/021-remote-authz.md`):
- Generated modules and device-served documents live in memory:
  `__qoreMountFiles({path: text})` (`memory-files.*`) -> a `:/qore-memory/<n>` dir.
  No temp dirs in a host: it normally ends by a signal and would leave them.
- The generated module is `State`; `Device` is a second qmldir naming its files
  (`device-proxy.js` `ALIAS`): one set of types, one `Remote`.
- `state-publisher.js` = the served half of the state seam (wire interface, fan-out,
  `call`/`set`), for `--serve-state` peers and for the tabs of `--serve-web
  --shared-state`. Roles, identity and log channel stay in `serve-state-host.js`.
- `--shared-state` (`share()` in `state-publisher.js`, also used by the demo page's
  `wasm-wui.js`): the document lives in the HOST engine, each tab's relay has one end
  of a `LocalLink` (`local-link.*`, JSON text, delivered from the event loop) through
  `Session.setGlobal("__qoreStateLink")`. What the host sends during `open()` is
  returned by it: state is there for the first paint. A session that ends must
  `leaveState()`. A page request waits for the calls its document made (`whenAnswered`,
  200 ms at most), then renders again. Test: `tests/tui/test-wui-shared-state.sh`.
- A `Screen` as the document of `--serve-web` (`probe.rootHas(url, "ttyDevice")`) is loaded by
  `web-screen.qml`, a `Page` with one `Terminal`: transport, login and lifetime are those of any page.
  Its end (`done`, Ctrl+C without `done`, `quitRequested`) closes with 4003, status `ended` in `wui.js`:
  no reconnect, which would start it again. Test: `tests/tui/test-wui-screen.sh`. `--serve` ends a
  session by the same three; both tear down from the event loop, since a screen may quit in `load()`.
- `_`-prefixed device members are private; principal lookups go through
  null-prototype table + `shared.lookupPrincipal`.
- The client trusts nothing a device sends: `proxy.frameError(f)` before an
  `iface` frame is cached or generated from; wire keys only into null-prototype
  tables; an mDNS answer never lowers the transport (`announcedLinkError`).
- A `set` is not echoed to its writer; the writer IS sent derived properties and
  the final value when it differs (`settleWrite`). Clients apply their own write.
- A dead peer closes nothing: clients ask (`{t:"ping"}` after 10 s of silence, 5 s for
  the `pong`) once a device has answered one; never before the peer is identified.
  Not over BLE. Test: `tests/tui/test-rung5-silent.sh` (SIGSTOP).
- Startup checks go through `fail()` and nothing binds after one (`exit()` is
  deferred). Addresses via `shared.parseBind`/`urlHost`, document paths via
  `shared.docUrl` — never `"file://" + path`.
- `_authorize` is asked about every member `_acl` lets through, named or not.
- Every `HttpServer` of a host goes through `shared.limitServer()` (body 64 KiB,
  `QOREJS_MAX_MESSAGE` 4 MiB, `QOREJS_MAX_BACKLOG` 8 MiB; a peer over it is dropped).
  On `tcp://` the terminal does the same (`DeviceTty`, `lib/tui/terminal/`).
- A device value may have no JSON form: send through `sendTo`/`broadcast` only.
- Multi-client tests assert only peer-LOCAL invariants.
- The connect-time dump lands AFTER `Component.onCompleted` (bindings fine,
  imperative reads not).
- Any reader of a served `ttyDevice` must connect before the document loads
  (between `JsSession`'s log brackets). `AutoTty` picks telnet vs stream per peer.
- WUI host rules: `lib/wui/CLAUDE.md`.
- mDNS (`remote-shared.js` `announceMdns`/`resolveMdns`/`browseMdns`):
  serve hosts announce on a wildcard bind; an `mdns:<name>` client address
  runs `mdns-endpoint.js` INSTEAD of the client (async resolve, then it
  rewrites `argv[1]` and starts the client; mode via `__qoreMdnsMode`).
  Resolve candidates in PARALLEL — a miss costs Avahi's 5 s timeout. IPv4
  needs `protocol 0` AND `aprotocol 0`. Browse via `Server2.ServiceBrowserPrepare`
  + `Start` (no race). Tests bind 0.0.0.0: resolved addresses are LAN ones.
  Avahi lifecycle (restart, late start, host rename) is tested without root
  against `tests/tui/fake-avahi.py` on a private bus via
  `DBUS_SYSTEM_BUS_ADDRESS`; a new announcement first ends the subscriptions of the
  one before it.

## WASM host (`plans/027-wui-local-home.md`, `wasm/`, `wui-wasm.html`)

- Wasm code is `EMSCRIPTEN`/`Q_OS_WASM`-guarded; desktop untouched.
- No handshake headers from a browser WebSocket (`QOREJS_REMOTE_TOKEN` can't
  work from wasm — `QOREJS_ALLOW_ORIGIN` is the gate).
- An allow-listed foreign browser may skip the cookie and identify by `hello`
  (`installAuth` `helloIdentifies`) — state seam ONLY, never a host without
  `hello`.
- The page's token lives in localStorage per endpoint; page `?env.` knobs are
  `QOREJS_*` only, never tokens.
- `QT_WASM_EXTRA_EXPORTED_METHODS` is ONE comma string.
- BLE link (`?ws=ble:`): page owns Web Bluetooth + `lib/ble-frames.js`; whole
  frames cross via `BleLink` (`wasm/in-page-socket.*`, an `EM_ASM` object
  literal needs wrapping parens). Device half: `app/qorejs/ble-seam.js`, one
  central at a time; it links on the RX read, which needs TX subscribed first.
- Demo page (`site/`, `plans/034-wui-github-pages.md`): `build-wasm/pages/`, static files.
  `wasm-wui.js` runs documents the page hands over, one Session and one named channel
  (`WuiChannels.make/drop`) per pane; `window.__qoreApp = "wui"` picks the mode. A pane is an
  iframe WITHOUT `allow-same-origin`, since a document may be a stranger's: never add it, nor
  `geolocation` to its `allow` (`site/ride.js` has a made-up position).
  For the same reason one from a link, or a changed one that comes back, waits for Run.
  `browsers` of an example in `site/site.js` says how many panes it has, whose they are and at
  which address they start; without it there is one. `site/tickets.qml` is the array
  version of `examples/wui/tickets/tickets.qml`: a rule changed in one has to change in the
  other (`tests/test-wui-tickets-demo.js` gives both the same calls). `site/traffic.js` words
  every message of `docs/wui/spec.md` §2: a new kind of message gets its words there.
  `CliWeb` is linked into the wasm build like `Wui`; `lib/cli.js` is at `:/lib/`, where
  `../../lib/cli.js` of a mounted document leads.
- Smoke: `QOREJS_WEB_SMOKE=1 tests/tui/test-wasm-offline-start.sh`,
  `tests/tui/test-wasm-ble.sh` (fake `navigator.bluetooth` over ws),
  `tests/tui/test-wasm-site.sh` (the demo page).
  Rebuild first with emsdk loaded (`source ~/dev/emsdk/emsdk_env.sh`).
- Service worker (`wasm/sw.js`, `build-wasm/web/` only) installs only from a
  TRUSTED https origin. Chrome's `--ignore-certificate-errors` lets it install
  anyway — test SW behavior with `--ignore-certificate-errors-spki-list`.
  Never let it handle `/_qore/`.
- `build-wasm/web/qorejs.wasm` is `wasm-opt -Oz` + stripped (~8.4 MB), with
  gzip siblings `serveStatic` sends compressed; the build-tree copy keeps DWARF.
  Debug the device-served page with `-DQOREJS_WASM_WEB_OPTIMIZE=OFF`.

## REPL (`-i`, `docs/qorejs/08-repl.md`)

Two front-ends over one `Repl` core (`lib/qore-runtime/repl.*`, global `repl`),
chosen by stdin AND stdout being a TTY:
- TTY ⇒ `repl-tui.qml` (qrc, `runReplTui`): readline editing (in `Input`),
  history (`$HOME/.config/qorejs/history`, JSON per line), Ctrl-R (host-owned in
  `repl-tui.qml`), TAB completion (`repl.complete`), signature help, `ls`-style
  columns, the `tui` modal global. Shared with `lib/cli-tui.qml`: `lib/modal-host.js`,
  `lib/prompt-line.js`.
- Piped ⇒ cooked-mode reader (`repl-mode.*`, `QSocketNotifier`).
- Both event-loop-native; EOF abandons pending async; `...` continuation via
  `repl.isComplete`; `.exit`, `.help`.
- Tests: `tests/test-repl.sh`, `tests/test-repl-tui.sh`,
  `tests/tui/test-repl-modal.sh`.
