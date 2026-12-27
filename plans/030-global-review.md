# 030 — Global code review

Status: **done** — slices 0-15 (2026-12-26). R15-12 done in plan 031. Left: a `Repeater` that keeps its delegates (`plans/032-repeater-keeps-delegates.md`). Baseline commit: `bb7b308`.

Whole-project re-review, partitioned by subsystem because one pass over ~61k
lines of production code would only skim. One slice per session; this file
carries the state between sessions.

## Slices

Riskiest first. "Reviewed at" is the commit whose full content was read; later
changes to a finished slice need only a diff review from there.

| # | Slice | Paths | Lines | State | Reviewed at |
|---|---|---|---|---|---|
| 0 | Baseline: tests, sanitizers, static analysis | everything | - | done | `5b0c9f7` |
| 1 | Remote/serve hosts, authz, TLS, device seam | `app/qorejs` (incl. `wasm/`), `app/qorejs-ca`, `lib/device-*` | 7.3k | done | `1784403` |
| 2 | Core + runtime | `lib/qore-core`, `lib/qore-runtime`, `app/qoreml` | 4.0k | done | `53c0f22` |
| 3 | Network + HTTP server | `lib/qt-bindings/{network,httpserver,lognet}` | 3.2k | done | `67f9737` |
| 4 | WUI C++ | `lib/wui` except `web/` | 4.6k | done | `017fb76` |
| 5 | Browser side | `lib/web`, `lib/wui/web`, `lib/cli-web` | 3.4k | done | `9f70ea8` |
| 6 | D-Bus + BlueZ scripts | `lib/qt-bindings/dbus`, `lib/bluez-*.js` | 3.4k | done | `4dda733` |
| 7 | Bluetooth + J-Link | `lib/qt-bindings/{bluetooth,jlink}`, `lib/ble-frames.js` | 6.4k | done | `13abd8a` |
| 8 | Core bindings, SQL, serial | `lib/qt-bindings/*.{h,cpp}`, `sql`, `serial` | 3.3k | done | `b3e29c6` |
| 9 | TUI terminal layer | `lib/tui/{terminal,vt,input,render}` | 3.9k | done | `b9cf41c` |
| 10 | TUI item/screen core | `lib/tui/*.{h,cpp}` | 6.4k | done | `828563d` |
| 11 | TUI widgets | `lib/tui/widgets`, `lib/tui-qml` | 7.7k | done | `ca398dc` |
| 12 | Logging + `Qore` singletons | `lib/log`, `lib/log-view`, `lib/qore-qml` | 3.8k | done | `5a89eda` |
| 13 | CLI + remaining JS libs | `lib/cli.js`, `lib/cli-*.qml`, `lib/modal-host.js`, `lib/qr.js`, `lib/test.js` | 3.2k | done | `687e690` |
| 14 | Test gaps, examples, docs drift, packaging, CI | `tests`, `examples`, `docs`, `buildroot`, `packaging`, `cmake`, `scripts`, `.github` | sampled | done | `2801d8a` |
| 15 | Cross-cutting: layering, duplication, API consistency, parked findings | everything | - | done | `eb34c63` |

## Procedure per slice

1. Read whole files, not diffs, plus the area's nested `CLAUDE.md`.
2. Checklist: correctness; ownership/lifetime (QObject parents, V4 GC,
   `EventTracker` retain/release balance); trust boundaries (peer input, sizes,
   paths, authz before effect); error paths; blocking calls and unbounded growth;
   `CLAUDE.md` rule violations; dead code; missing tests.
3. Confirm each finding by a repro or a complete code trace. Otherwise log it as
   `unconfirmed`, never as a bug.
4. Log it below, triage with Denis, then fix in separate commits. Each bug fix
   gets a regression test.
5. Update the slice row: state and reviewed commit.

Rules: critical bugs are fixed immediately. Design and refactoring ideas are
parked for slice 15 so early slices do not churn later ones. Agent-based review
(`qt-cpp-review`) only for slices 1-4, and only if Denis agrees.

## Findings

ID = `R<slice>-<n>`. Severity: critical / high / medium / low.
State: open / unconfirmed / fixed (`commit`) / wontfix (reason) / parked.

| ID | Sev | Where | Finding | State |
|---|---|---|---|---|
| R0-1 | high | `lib/qore-runtime/runtime-setup.cpp` (`makeRuntime`) | Crash at exit (SIGSEGV or SIGABRT) with an `XMLHttpRequest` in flight. The engine is never deleted, so its network thread outlives `QCoreApplication` and dispatches events with no application object. Replaces the script's exit code with 134/139. | fixed (`be1c442`) |
| R0-2 | medium | `tests/tui/test-wui-rung0.sh` (`origin_check`) | Ignores the client's exit status and greps only its output, so R0-1 crashed inside a passing suite. Check other helpers for the same pattern. | fixed (`9dd810a`), with R14-10 |
| R0-3 | low | `tests/test-lognet.js` | Intermittent: 0 of 2 records received after 900 ms. Cause unknown. | not seen any more: 240 of 240 runs passed in slice 12, 24 at a time |
| R1-1 | critical | `app/qorejs-ca/qorejs-ca` (`die`) | `die()` calls the deferred `exit()` and returns, so every refusal carries on: a second `init` prints "a CA already exists" and then overwrites `ca-key.pem` and `ca.pem`; `issue` with a bad IP or no CA still reports "issued". `test-qorejs-ca.sh` checked only the exit code, which is 1 either way. | fixed (`c34b9ea`) |
| R1-2 | high | `remote-shared.js` (`loadPrincipals`, `webSessions`), `serve-web-host.js` | `--serve-web` fails open: a set but unusable `QOREJS_REMOTE_TOKENS` / `_ACL` (bare token, misspelled `token` key) leaves zero credentials, so no login is asked and the app is served to everyone. The other hosts deny everybody instead. | fixed (`067fe2a`): all hosts refuse to start |
| R1-3 | high | `lib/device-proxy.js` (`generateType`), `remote-state-host.js` | Code injection from the device: `f.id` goes raw into the generated QML, so a hostile or spoofed device runs code on the client. Repro wrote a file through `QFile`. Also: `f.name` is used as a file name (`../../x` writes outside the temp dir), and U+2028 in `typeName` ends the comment it is in; an object id of `__proto__` wrote device values into `Object.prototype` (found while fixing). | fixed (`bb95a6b`) |
| R1-4 | high | `serve-state-host.js` (`writer`), `lib/device-remote.qml` (`setProp`) | The writing client goes stale. Suppression covers every NOTIFY raised during the `set`, not only the written property: derived properties (`hot: temp > 30`) and a clamped value never reach the writer. The native proxy also never applies its own write, so `setTemp(50)` leaves `temp` at 20; the browser client is optimistic, the local relay follows the device. | fixed (`3028c2c`) |
| R1-5 | high | `remote-shared.js` (`resolvedHost`), `mdns-endpoint.js` | `mdns:<name>` takes ws/wss from the peer's TXT record, and an explicit scheme beats `QOREJS_TLS_CA`. A spoofed announcement with `scheme=ws` gets the bearer and hello tokens in clear text. Clear-text send with a CA configured reproduced; the mDNS half is a code trace. | fixed (`ef1fc89`) |
| R1-6 | medium | `remote-client.qml` | `--remote-ui host:port` ignores `QOREJS_TLS_CA` when it picks a scheme and sends both tokens over plain ws; `--remote-state` picks wss. | fixed (`4e24231`) |
| R1-7 | medium | `serve-state-host.js` (`allowed`) | `_authorize` is never consulted when no `_acl` rule covers the member, or there is no `_acl`: a document relying on the hook alone is fully open. The docs say only "after the rule". | fixed (`4e24231`) |
| R1-8 | medium | `serve-state-host.js` (`sendTo`, `dropPeer`) | A value JSON cannot encode (a method returning a QObject, a circular `var`) retires the peer without closing its socket. The client still shows connected, its state is frozen and its calls never settle. | fixed (`4e24231`) |
| R1-9 | medium | `lib/device-remote.qml` (`call`) | A call made while the link is down goes to a closed socket and never settles, also not after a reconnect. | fixed (`4e24231`) |
| R1-10 | medium | `lib/device-remote.qml` (`_proxies`) | One proxy per object id: with two instances of a device type only the last one gets updates. The local relay serves both. | fixed (`4e24231`) |
| R1-11 | medium | `remote-shared.js` (`listenOn`) | Only one of `QOREJS_TLS_CERT` / `_KEY` set: silently serves plain ws. Should refuse to start. | fixed (`4e24231`) |
| R1-12 | medium | `serve-host.js` | `--serve tcp://` with `QOREJS_REMOTE_TOKEN` set serves without authentication and without a warning (with principals it refuses). The docs do say tcp has no auth. | fixed (`4e24231`) |
| R1-13 | medium | `serve-web-host.js` (`--broadcast`) | `--broadcast --device` does not start (`module "Device" is not installed`): the shared session never gets the generated module's import path. This is the combination the comments recommend for exclusive hardware. | fixed (`4e24231`) |
| R1-14 | medium | serve hosts, `js-http-server.cpp` (`send`) | No backpressure: a peer that stops reading grew the host by about 7.5 MB/s on a fast stream, without limit. Needs `bytesToWrite` from the binding. | fixed |
| R1-15 | medium | `remote-state-host.js`, `serve-web-host.js` | The generated-module temp dir is never removed (the engine is leaked at exit). 189 `qorejs-*` directories were in `/tmp`. | fixed: for a clean exit (`be1c442`), then for good, the files are in memory (`f7d75cb`) |
| R1-16 | low | `serve-host.js` | After a config error (bad ACL, tcp with principals, wss without cert) the script goes on, binds, and prints the "serving" line before the deferred exit lands. Exit code is right. | fixed (`4e24231`) |
| R1-17 | low | `serve-host.js` (`MAX_PENDING`) | `QOREJS_MAX_PENDING=0` refuses every peer on the screen seam; the docs and the state seam say 0 disables the cap. | fixed (`4e24231`) |
| R1-18 | low | `serve-state-host.js` (`methods`) | Plain-object lookup: `hasOwnProperty`, `toString` and `constructor` are callable by a peer; the first reveals private `_` names. | fixed (`4e24231`) |
| R1-19 | low | `remote-shared.js` (`webSessions`) | Two tokens for one principal: only the last works for a browser login, both work for `hello`. | fixed (`4e24231`) |
| R1-20 | low | `serve-web-host.js` (`makeDeviceModule`) | `errorString` without parentheses: a missing `--device` file prints `function() { [native code] }`. | fixed (`4e24231`) |
| R1-21 | low | `lib/device-proxy.js` (`generateBridge`) | The bridge table keeps members the proxy dropped: a device property named `root` makes the local relay throw, and no later property is bound. | fixed (`4e24231`) |
| R1-22 | low | serve hosts, `remote-state-host.js` (`qmlUrl`) | `"file://" + path` is not encoded: `a%20b/x.qml` does not load. `a#b/x.qml` fails too. | fixed (`4e24231`) |
| R1-23 | low | serve hosts | `[::1]:4242` cannot be bound (brackets are passed on); `::1:4242` binds but prints an invalid URL. Found while fixing: an address without a port (`192.168.1.5`) was taken as port 192 on every interface. | fixed (`4e24231`) |
| R1-24 | low | `repl-mode.cpp` (`onReadyRead`) | Piped `-i` drops a last line without a newline: `printf 'print(1)' \| qorejs -i` prints nothing, exit 0. Found while fixing: `exit(3)` on the last line exited 0, the EOF behind it won. | fixed (`a8b8667`) |
| R1-25 | low | `serve-state-host.js` (`set`, `srcget`) | A `set` of the wrong type gets no error frame (fixed with R1-4). `srcget` reads the bundle before checking the capability, so a refused peer learns whether source is served. `methodSet` / `signalSet` are unused. (Code trace for `srcget`.) | fixed (`4e24231`) |
| R2-1 | critical | `worker.cpp` | A `Worker` never ran on its own thread: the function was connected to `started()` with the `QThread` as context, which lives in the creating thread. It ran nested in the main loop and froze it (0 ticks of a 50 ms timer in 1.5 s of work), and left the main thread's tracker pointers dangling. Since v0.5; every Worker test passed. | fixed (`be1c442`) |
| R2-2 | high | `worker.cpp` | Worker lifecycle: a process with a finished or terminated worker never exits; `terminate()` before the loop runs is lost; a collected running worker aborts the process (134); messages to an ended worker pile up. | fixed (`be1c442`) |
| R2-3 | medium | `worker.cpp` | Worker errors vanish: missing script, throw at top level or in a module, throw in either `onmessage`. | fixed (`be1c442`) |
| R2-4 | high | `runtime-setup.cpp` (`makeRuntime`) | A `QFile` written and not closed loses its data: the engine is leaked at exit, so nothing is flushed. Same cause as R0-1. | fixed (`be1c442`) |
| R2-5 | high | `runner.cpp`, `esm-loader.cpp`, `require.cpp`, `timers.cpp`, `signal-handler.cpp`, `repl.cpp`, `session.cpp` | Only `isError()` decides whether something was thrown. `throw "x"` exits 0 without a word, a module that throws a string is returned half-built. An `.mjs` that throws anything, an `Error` too, exits 0 silently. The reverse: a script ending in an `Error` value exits 1. | fixed (`8ec9732`) |
| R2-6 | high | `qore-core/promise.cpp` | `signalToPromise` with an unknown signal releases a tracker it did not retain: the process hangs, or quits with 0 while other work is pending. | fixed (`8ec9732`) |
| R2-7 | medium | `session.cpp`, `timers.cpp`, `promise.cpp`, `gc-pin.h` | A destroyed `Session` keeps the tracker retained for its timers and pending promises, so the host never auto-quits; a listening `QTcpServer` of it keeps its port. | fixed (`8ec9732`) |
| R2-8 | medium | `session.cpp` | A host object given to `load()` (`{ dev: file }`) is deleted with the session. | fixed (`8ec9732`) |
| R2-9 | medium | `session.cpp` | Objects and arrays do not cross the session seam: `get`/`invoke` give `undefined`, `set` stores `undefined` and returns true, `on` gives `{}`. A `QObject` does cross, against the documentation. | fixed (`8ec9732`) |
| R2-10 | medium | `require.cpp`, `session.cpp` | `setRootDir()` has no effect: `require("./x")` in a session's document resolves against the process's working directory. Affects `--serve` and `--serve-web` started from elsewhere. | fixed (`8ec9732`) |
| R2-11 | medium | `esm-loader.cpp` | `importModule("./x")` in a required module resolves against the main script's directory. | fixed (`8ec9732`) |
| R2-12 | medium | `runner.cpp` | `importModule(__filename)` in the main script crashes (139): the quirk #39 guard knows only `require()`d files. | fixed (`8ec9732`) |
| R2-13 | medium | `session.cpp` | `invoke("deleteLater")` deletes the root behind the session's back; the next call or `destroy()` crashes (139). | fixed (`8ec9732`) |
| R2-14 | medium | `signal-handler.cpp` | If `pipe()` fails, `onSignal("SIGTERM")` makes the process ignore SIGTERM. The pipe is blocking and inherited by children; the handler does not save `errno`. | fixed (`8ec9732`) |
| R2-15 | low | `session.cpp` (`SignalRelay`) | An `on()` callback that calls `destroy()` and then throws makes the relay read its own freed members. Code trace. | fixed (`8ec9732`) |
| R2-16 | low | `require.cpp`, `esm-loader.cpp` | A directory `util/` hides `util.js`. | fixed (`8ec9732`) |
| R2-17 | low | `require.cpp` | Line numbers in required modules are one too high. | fixed (`8ec9732`) |
| R2-18 | low | `session.cpp` | The first `Session` resets an embedder's `maxSessions` to 16. | fixed (`8ec9732`) |
| R2-19 | low | `native-bindings.cpp`, `qoreml-main.cpp` | `QML_IMPORT_PATH=a:b` searches `b` first; Qt searches `a` first. | fixed (`8ec9732`) |
| R2-20 | low | `runner.cpp` | An empty script exits 1 without a message. | fixed (`8ec9732`) |
| R2-21 | low | `session.cpp` | A failed `load()` with an origin set leaves its log scope connected to the device, and can leak the component. Code trace. | fixed (`8ec9732`) |
| R2-22 | low | `session.cpp` | `set()` of an unknown property says "no such property" and creates it; a read-only one gets the same message. | fixed (`8ec9732`) |
| R2-23 | low | `repl.cpp` | A nested `evaluateLogged()` ends the outer capture. The previous message handler is stored after the new one is live, a race now that workers are threads (the race is a code trace). | fixed (`8ec9732`) |
| R2-24 | low | `timers.cpp` | `setTimeout(undefined, 10, 1)` is not refused; a delay above 2^31 ms fires at once. | fixed (`8ec9732`) |
| R2-25 | low | `signal-handler.cpp` | Two engines with POSIX signals enabled share one static pointer; the later one takes the signals. Embedders only. Code trace. | fixed (`8ec9732`) |
| R2-26 | low | `js-io-device.cpp`, `native-bindings.cpp` | A comment that describes something else; a type declared twice. | fixed (`8ec9732`) |
| R3-1 | critical | `js-network-access-manager.cpp`, `js-http-server.cpp`, `js-dbus-connection.cpp`, `js-tcp-socket.cpp`, `js-ssl-socket.cpp` | Regression of `8ec9732` (R2-7): objects with a live resource are now deleted with their engine, and these destructors could not take it. Every exit crashed (139) with a request in flight, an open `stream()` or an exported D-Bus object; so did a host when a `Session` with a pending request ended. Debug builds also aborted with a connected socket. | fixed (`e98ce37`) |
| R3-2 | high | `js-http-server.cpp`, `js-host-info.cpp`, `js-network-access-manager.cpp` | The engine is one pointer per thread, set by the last `require()`. When the document of a `--serve-web` host requires `qore:httpserver`, the first visitor turns every later answer of the host into an empty 204; when that session ends, the next request can crash the host (139). `QHostInfo.lookup` never settles. | fixed |
| R3-3 | high | `js-http-server.cpp` | `import Qore.HttpServer` without a `require` has no engine at all: every request gets 500, under `qoreml` and `qorejs`. | fixed |
| R3-4 | high | `js-http-server.cpp` (`setWebSocketAuth`) | The gate fails open: a hook that throws a non-`Error` (`throw "no"`) or returns a Promise (also a rejected one) admits the peer. The documentation promises fail closed. The in-tree hosts return plain values and are not affected. | fixed |
| R3-5 | high | `js-network-access-manager.cpp` | A finished reply is kept, body included, until its manager goes: 400 requests of 1 MB on one manager took the process from 27 to 441 MB. | fixed |
| R3-6 | medium | `js-tcp-socket.cpp`, `js-ssl-socket.cpp`, `js-udp-socket.cpp`, `js-host-info.cpp` | A connection that is refused or aborted, a failed `bind()`, and a lookup whose engine goes keep the event tracker: the process never ends. | fixed |
| R3-7 | medium | `js-http-server.cpp` | Only `isError()` decides whether a handler threw: `throw "x"` in a route answers 200 with body `x`, in a `stream()` never answers. | fixed |
| R3-8 | medium | `js-http-server.cpp` (`buildResponse`) | Values silently lost: an array is answered as `{}`; an object as descriptor `body` as an empty body. | fixed |
| R3-9 | medium | `js-http-server.cpp` | Request bodies have no limit, and are read before any handler can check who asks: 300 MB posted to an unknown path took the host to 960 MB. Qt has a limit only since 6.11 (32 MiB). | fixed |
| R3-10 | medium | `js-http-server.cpp`, `js-web-socket.cpp` | Incoming WebSocket messages have no limit: one unfinished message of 400 MB took the host to 861 MB. | fixed |
| R3-11 | medium | `js-http-server.cpp` (`serveStatic`) | Every request reads its whole file into memory: three slow downloads of 150 MB took 497 MB. | fixed |
| R3-12 | medium | `js-http-server.cpp` (`stream`) | A handler is not told that its client left, and writes on for good. One that throws after its first write leaves the response open. | fixed |
| R3-13 | medium | `js-http-server.cpp` (`listenTls`), `js-ssl-socket.cpp` | Only the first certificate of the file is sent, so a certificate with an intermediate fails verification (needed for `plans/027-wui-local-home.md` §6). | fixed |
| R3-14 | medium | `js-http-server.cpp` (`serveStatic`) | A root with a trailing slash or a symlink in its path answers 403 for every file. | fixed |
| R3-15 | low | `js-http-server.cpp` | `listen()` after `close()` returns 0. | fixed |
| R3-16 | low | `js-http-server.cpp` | HEAD is answered with a body; static files are also served for POST and DELETE. | fixed |
| R3-17 | low | `js-http-server.cpp` (`serveStatic`) | The mount `/s` also answers `/sa.txt`. 403 against 404 tells which files exist outside the root. | fixed |
| R3-18 | low | all `listen`/`bind`/`connect` | A port out of range wraps: 70000 listens on 4464. | fixed |
| R3-19 | low | `js-udp-socket.h` | The sender of a datagram cannot be read, so a script cannot answer one. The comment speaks of accessors that do not exist. | fixed |
| R3-20 | low | `js-tcp-server.cpp` | An accepted connection does not hold the event loop: the process ends when the server closes. | fixed |
| R3-21 | low | `js-web-socket.cpp` | A message sent before the connection is up is dropped without a word; a second `open()` drops the first connection without `closed`. | fixed |
| R3-22 | low | `js-ssl-socket.h`, `js-host-info.h`, `js-network-access-manager.cpp` | Comments claim a TLS server and a shim in `register-all.cpp`; a request without a URL returns `null` without a reason. | fixed |
| R3-23 | low | `js-web-socket.cpp` (`closed`) | Found in slice 7. After a message over the limit, `closed` sometimes reports 1002 instead of 1009 (7 of 24 runs over TLS with a loaded machine): Qt changes `closeCode()` while it reads the fragments still on their way. The peer always gets 1009. `tests/test-http-limits.sh` fails now and then because of it. | fixed (`9dd810a`) |
| R4-1 | high | `wui-repeater.cpp` (`setDelegate`, `setKeyField`) | Both empty the row list without checking that `syncOnce()` is walking it. A row whose `Component.onCompleted` leads to another `delegate` (`delegate: compact ? c2 : c1`) crashes the process (139); under `--broadcast` that ends every viewer's page. | fixed (`68f1f5b`) |
| R4-2 | high | `wui-route.cpp` (`evaluate`), `wui-router.cpp` (`go`) | A redirect from a page's `Component.onCompleted` (`router.replace("/login")` in the delegate of `/admin`) shows both pages: the outer call installs the `/admin` page although its route no longer matches. The browser history loses the page before. | fixed (`68f1f5b`) |
| R4-3 | high | `wui-router.cpp` (`pathOf`), `wui-sync.cpp` | `Router { perViewer: true }` in the default hash mode: the part after `#` is cut from a viewer's location, so every viewer stays on `/`, whatever link is clicked. The documentation does not ask for path mode. | fixed (`68f1f5b`) |
| R4-4 | high | `wui-sync.cpp` (`interactive`) | Security: a forged frame operates a control inside a disabled `Fieldset`, and writes to a `readOnly` `Input` or `Textarea`. Only `disabled` on the control itself is checked, while `docs/wui/README.md` promises that the device accepts only what the rendered page could send. `Fieldset { disabled: page.principal === "viewer" }` protects nothing. `CliWeb` leaves such controls out and is not affected. | fixed (`68f1f5b`) |
| R4-5 | medium | `wui-sync.cpp` (`handleSet`) | As R4-4: a `Select` takes a value none of its options has, or that of a disabled option; `maxLength` is not checked. | fixed (`68f1f5b`) |
| R4-6 | medium | `wui-sync.cpp` (`onNotify`, `handleSet`) | When `onValueChanged` corrects the value (`value = value.trim()`), the correction counts as the writer's own edit: every other viewer gets it, the writer's browser keeps the uncorrected text. | fixed (`68f1f5b`) |
| R4-7 | medium | `wui-sync.cpp` (`onMessage`, `fromWire`) | Honest races count as refused frames and are never forgotten: 21 clicks on a button that was just removed, over any length of time, close the connection and end the session without its grace period. So do 21 edits of a text longer than 64 K characters. | fixed (`68f1f5b`) |
| R4-8 | medium | `wui-router.cpp` (`go`) | With `perViewer`, `navigate()` to the path the document has already does nothing, so viewers who are elsewhere stay there. Documented: "still moves everyone". | fixed (`68f1f5b`) |
| R4-9 | medium | `wui-route.cpp` (`componentComplete`), `wui-slot.cpp` | A `Route` inside another route's page or a `Repeater` row never shows: it looks for its `Page` before it is attached ("a Route must be inside a Page"). `plans/020-wui.md` §9.18a describes it as working. | fixed (`68f1f5b`) |
| R4-10 | medium | `capabilities/Capability.qml`, `wui-sync.cpp` (`flushPushes`) | With `perViewer`, a call sent to a viewer whose route does not hold the element never settles. A call that fails in every browser holding the element does not settle either while another viewer is connected. | fixed (`68f1f5b`) |
| R4-11 | medium | `wui-sync.cpp` (`peerIndex`, `visibleTo`) | With `perViewer`, inserting or sorting a list is quadratic per viewer, and splits both paths for every row: 1600 rows with 5 viewers block the host for 4.2 s (0.18 s without `perViewer`). | fixed (`68f1f5b`) |
| R4-12 | medium | `wui-router.cpp` (`setLocation`, `href`) | Paths are decoded before they are split and never encoded again: `/item/a%2Fb` matches no route, `/item/a%3Fb` puts `/item/a?b` in the address bar and opens another item after a reload. `navigate("/item/1#sec")` in path mode keeps `#sec` in `path`. | fixed (`68f1f5b`) |
| R4-13 | medium | `wui-html.cpp` (`sanitizeInline`) | Server-side rendering of `html` is quadratic for unfinished tags: 192 KB block the host for 3.0 s. When the regular expression gives up (a tag of about 100 KB), the rest of the markup is dropped without a word until the browser hydrates. | fixed (`68f1f5b`) |
| R4-14 | medium | `wui-sync.cpp` (`back`) | With `perViewer`, one viewer's click that calls `router.back()` sends every viewer's browser one page back. | fixed (`68f1f5b`) |
| R4-15 | low | `wui-sync.cpp` (`render`) | Server-side rendering for a deep path leaves its route alive when no viewer is connected. | fixed (`68f1f5b`) |
| R4-16 | low | `wui-sync.cpp` (`sendSubtree`) | Without `perViewer`, the ids sent to a viewer are never forgotten: 4 MB more after 400,000 rows on one connection. | fixed (`68f1f5b`) |
| R4-17 | low | `wui-sync.cpp` (`attach`, `sendSubtree`) | A channel that emits `closed` inside `send()` leads to a use after free. The hosts cannot trigger it, because an accepted socket is dropped in a later event (8 runs with a peer that stops reading, 0 reports). | fixed (`68f1f5b`) |
| R4-18 | low | `wui-element.cpp` (`appendData`) | A non-visual child that was destroyed stays in `data`; reading it from a script crashes (139). | fixed (`68f1f5b`) |
| R4-19 | low | `wui-sync.cpp` (`insFrame`) | A handler connected after an element was sent never fires, because the browser does not learn about it. A later change of `tag` is ignored as well. | fixed (`68f1f5b`) |
| R4-20 | low | `wui-element.cpp` (`push`) | Pushes on an element that is in no page wait without a limit. | fixed (`68f1f5b`) |
| R4-21 | low | `wui-sync.cpp` (`fromWire`, `applyBreakpoint`) | A number from the browser is converted to an integer before its range is checked, which is undefined for a huge one. `<algorithm>` is missing. Code trace. | fixed (`68f1f5b`) |
| R4-22 | critical | `wui-slot.cpp`, `wui-route.cpp`, `wui-repeater.cpp`; `tui-item.cpp`, `tui-repeater.cpp` | `QQmlContext::setContextProperty()` can leave the freed name in the context, and a later garbage collection crashes the process (139): V4 quirk #42. Needs a page to go and another to come while a collection is under way. Found by the test of this batch, older than it. | fixed (`1c34e39`) |
| R4-23 | low | `wui-element.cpp` (`appendData`) | An element pushed into a second parent's `data` stayed in the list of the first as well. | fixed (`68f1f5b`) |
| R5-1 | high | `lib/web/wui.js` (`_snapshot`, `_isDraft`) | Opening a page writes values nobody entered. Whatever the browser shows differently from the document counts as typed text and is sent as soon as the socket is up: a `Range` with `value: "37"; step: "10"` becomes 40, one from 0 to 1 without `step` turns 0.5 into 1, a `Select` without a value becomes its first option, a `Color` `#000000`. With server-side rendering at every page load, with `--broadcast` and `--no-ssr` at every reconnect. `onValueChanged: device.level = value` then changes the device. | fixed (`78bd679`) |
| R5-2 | high | `wui.js` (`_hookSchedule`), `capabilities.js` | Hooks wait for an animation frame, and a hidden tab gets none. A `Notification` whose text has just changed, or whose page reconnected in the background, is not shown while the tab is hidden, and its Promise never settles. `SoundEffect` the same. Documented as "for a page nobody looks at". | fixed (`78bd679`) |
| R5-3 | high | `wui.js` (`_wireOwned`, `_place`, `_adoptNode`) | The patcher forgets the user's own last input and goes on with the last value from the server. Closing a `Details` one has opened is never reported; a `Select` jumps back to the old choice when an option is added, while the document has the new one; a field the user emptied has the old text again after a reconnect. | fixed (`78bd679`) |
| R5-4 | medium | `wui.js` (`_wireOwned`) | Radio buttons: the browser unchecks the previous one without an event, so the document has both `checked`. Choosing the first again changes nothing there, and its `onCheckedChanged` stays silent. | fixed (`78bd679`) |
| R5-5 | medium | `wui.js`, `device-client.js`, `lib/device-remote.qml` | A device that loses power or leaves the network is not noticed: the page stays "open", without the veil, and shows its last values as current. Measured with the device's address taken away: Chrome gives up after 7.5 minutes. Only the server pings. `device-client.js` and `--remote-state` have the same gap (code trace). | fixed (`78bd679`) |
| R5-6 | medium | `wui.js` (`_listen`) | A handled click cancels the browser's action for everything inside the element: in a row with `onClicked`, checkboxes cannot be ticked, links do nothing, a form's button does not submit, `Summary` does not open. A checkbox with its own `onClicked` can never be ticked. | fixed (`78bd679`) |
| R5-7 | medium | `wui.js` (`_reset`) | After the grace period the page gets a fresh session, but the handlers of `Page` stay on the root element: every click or key on the page is reported twice, then three times. Its `attrs` and the title stay as well. | fixed (`78bd679`) |
| R5-8 | medium | `wui.js` (`_ins`, `_hydrate`) | An invalid attribute name (`attrs: ({ "a b": 1 })`) throws. With server-side rendering the whole patcher stops: the page looks right, but it never connects and shows no veil. Without it, the element and everything in it is missing. | fixed (`78bd679`) |
| R5-9 | medium | `wui.js` (`_place`, `_apply`) | The value of a `Select` is not applied to options in an `Optgroup`, nor again when options change their `value` (a `Repeater` without `keyField`): the wrong choice shows, or none, and R5-1 then writes it back. | fixed (`78bd679`) |
| R5-10 | medium | `wui.js` (`_recover`, `_claim`) | Typed text is lost in two windows: while the tree is sent again after a reconnect, and in a server-rendered field with a value before the script runs. `docs/wui/README.md` promises to keep it. | fixed (`78bd679`) |
| R5-11 | medium | `wui.js` (`_listenLocation`, `_watchMedia`) | A link followed (or a breakpoint crossed) while the tree is being sent never reaches the document: address bar and page disagree until the next navigation. | fixed (`78bd679`) |
| R5-12 | medium | `wui.js` (`sanitize`) | Quadratic for unfinished tags, like R4-13 was: 64 KB of `<b ` in `html` block the tab for 8.5 s. | fixed (`78bd679`) |
| R5-13 | low | `wui.js` (`_html`) | `html` that changed during an outage lands after the element's children instead of before them. | fixed (`78bd679`) |
| R5-14 | low | `wui.js` (`_apply`), `wui-sync.cpp`, `wui-html.cpp` (`cssName`) | `css: ({ "--accent": "red" })`: custom properties are dropped without a word, by the browser and by the server's rendering. | fixed (`78bd679`) |
| R5-15 | low | `wui.js` (`_apply`) | `value` raised together with `max`: the browser cuts it to the old maximum if `value` arrives first, and shows 100 for 150. | fixed (`78bd679`) |
| R5-16 | low | `wui.js`, `device-client.js` (`logout`) | `logout()` with the device out of reach reports success. The page says it is logged out, but the cookie is still valid. | fixed (`78bd679`) |
| R5-17 | low | `wui.js`, `device-client.js` (`open`) | A second `open()` leaves the first socket connected. | fixed (`78bd679`) |
| R5-18 | low | `wui.js` (`_loadScripts`) | A script that failed to load once is never asked for again: its hooks stay dead until a reload. | fixed (`78bd679`) |
| R5-19 | low | `capabilities.js`, `notification-sw.js` | `PositionSource` does not come back when the permission is granted again; one click on a notification counts twice after a failed service worker registration; `SoundEffect.playing` stays true when `source` changes; with two tabs, a click brings the last used one forward, not the one that showed the notification (code trace). | fixed (`78bd679`) |
| R5-20 | low | `wui.js` (`_listen`) | The Enter that ends an input method's composition (Japanese, Chinese) fires `enterPressed`. | fixed (`78bd679`) |
| R5-21 | low | `lib/cli-web/CliView.qml`, `lib/cli.js` (`resolvePath`) | A destroyed `CliView` (in a `Route`) stays subscribed: 5 views gone, 5 subscriptions left. The path `/constructor` shows a broken node instead of "no such node", on the command line too. | fixed (`78bd679`) |
| R5-22 | low | `lib/web/auto/index.html` (`parseArg`) | Text in a number argument is sent as `null`, and the device calls the method with 0. | fixed (`78bd679`) |
| R5-23 | low | `lib/web` | Dead code: `_probing`, `window.wuiApp`. `_sheets()` runs again for every element with `styles`: 2000 of them 154 ms on a PC. | fixed (`78bd679`) |
| R6-1 | critical | `js-dbus-connection.cpp`, `js-dbus-interface.cpp` (`s_engine`) | One engine pointer per thread, set by `require('qore:dbus')`. A QML document that only imports `Qore.DBus` has none: any peer that calls one of its methods with an argument ends the process (SIGSEGV), under `qorejs` and `qoreml`. After a Session that used `qore:dbus` is gone the host crashes on its next call; next to a live one the host gets values of the wrong engine and its callbacks never run. | fixed (`a8ae783`): `engineOf(this)` |
| R6-2 | critical | `dbus-marshal.cpp` (`encodeInto`), `js-dbus-interface.cpp` | libdbus aborts the process over a dict entry without a value and over an invalid name. `call("M", [{ a: null }])` does it, with and without a signature, and so does a peer's `GetAll` when a getter returns such an object. Also a service or method name with a space. An object nested 22 deep makes the bus close the connection. A refused array leaked 0.5 KiB. | fixed (`a8ae783`): a value is worked out in full before it is written; `TypeError` |
| R6-3 | high | `js-dbus-object.cpp` (`handleMessage`, `readProperty`, `handleProperties`) | Judges by `isError()`: `throw "refused"` in a method is answered as success, with an `out` type the thrown text is the result, a setter that refuses that way reports success, a getter's thrown text is served as the value. In an `async` method the caller gets no answer. An `Error` that was only returned counts as thrown. | fixed (`25b9f9b`) |
| R6-4 | high | `js-dbus-interface.cpp` (`onFinished`) | `callAsync` tells failure by a non-empty text, so an error reply without text arrives as success. The error's name is never available, sync or async, although `bluez-advertisement.js` promises it. | fixed (`25b9f9b`) |
| R6-5 | high | `js-dbus-interface.cpp` (`callAsync`, `subscribe`), `js-dbus-connection.cpp` (`subscribe`) | Nothing pins the wrapper. Collected with a call in flight, the callback never comes and the script ends with 0 as if done; collected with a subscription, the signals stop without a word. | fixed (`25b9f9b`) |
| R6-6 | medium | `js-dbus-object.cpp` (`sendError`, every `conn.send`) | A reply that cannot be sent is dropped, and the caller waits for its whole timeout (25 s). `reply.reject("Failed", ...)` is enough: an error name needs a dot. | fixed (`25b9f9b`) |
| R6-7 | medium | `js-dbus-object.cpp` (`handleMessage`, `Set`) | Only the number of arguments is checked, not their types: a method declared `in: "o"` runs with a number or a dict, a property of type `u` is set to a text. | fixed (`25b9f9b`) |
| R6-8 | medium | `dbus-marshal.cpp` (`encode`) | A numeric dict key that is no number becomes 0: `ManufacturerData: { "0xffff": ... }` advertises company 0. A boolean key is always false. | fixed (`25b9f9b`) |
| R6-9 | medium | `dbus-signal-relay.h`, `js-dbus-interface.cpp` | An exception in a signal or `callAsync` callback disappears; nothing is printed. | fixed (`25b9f9b`) |
| R6-10 | medium | `js-dbus-connection.cpp` (`setBus`), `js-dbus-object.cpp` (`doUnregister`) | After `bus` changes, `unregister()` goes to the new bus: `isRegistered()` is false and the object is still served on the old one. `propertiesChanged()` goes to the wrong bus too. | fixed (`25b9f9b`) |
| R6-11 | medium | `bluez-advertisement.js`, `bluez-gatt.js` (`_exportTree`) | A failure keeps the process alive: after a refused advertisement the script never ends. A GATT tree that fails halfway (`Flags: "read"`) stays half exported, and the next `register()` registers that half. | fixed (`25b9f9b`) |
| R6-12 | medium | `bluez-*.js` (`register`, `unregister`) | Overlapping calls: `unregister()` while `register()` is pending resolves, then BlueZ keeps a registration whose object is gone and `registered` is true. A second `register()` gets AlreadyExists and takes down the exports of the first, which then resolves. | fixed (`25b9f9b`) |
| R6-13 | medium | `bluez-agent.js` (`accept`) | A pairing handler that answers `null`, `0`, `""` or `"no"` accepts the pairing; only `false` refuses. `undefined` accepts by documentation. | fixed (`25b9f9b`) |
| R6-14 | medium | `bluez-gatt.js` (`StartNotify`, `_teardown`) | `notifying` stays true when the `StartNotify` handler throws and after `unregister()`: the next subscription never calls the handler. | fixed (`25b9f9b`) |
| R6-15 | low | `bluez-advertisement.js` (`update`) | A refused `update()` keeps its values, so BlueZ's next read of the properties fails. | fixed (`25b9f9b`) |
| R6-16 | low | `bluez-gatt.js` | The default write stores the value of a `prepare-authorize` request, which only asks. `Value: [300, -1, "x"]` is stored as 44, 255, 0. A lone surrogate gives wrong bytes. A characteristic added while `register()` is pending is silently missing. | fixed (`25b9f9b`) |
| R6-17 | low | `js-dbus-object.cpp` | An unregistered export stays with its connection: 73 MB after 10,000 rounds of export and unregister. | fixed (`25b9f9b`) |
| R6-18 | low | `dbus-marshal.cpp` | 2^63 as `x` is sent as -2^63 and 2^64 as `t` as 0. A text with a NUL is cut there. `g` refuses a signature with a container. | fixed (`25b9f9b`) |
| R6-19 | low | `dbus-marshal.cpp` (`readElement`) | An `as` inside a container is no real array: `Array.isArray` is false and sending it back throws. | fixed (`25b9f9b`) |
| R6-20 | low | `js-dbus-interface.cpp` (`call`) | A method that returns nothing gives `[""]` from `call()` and `[]` from `callAsync()`. | fixed (`25b9f9b`) |
| R6-21 | low | `js-dbus-connection.h`, `dbus-signal-relay.h` | A `DBusConnection("system")` also connects to the session bus. Any other bus name (`"System"`) silently means the session bus. A path that is taken fails without a reason. | fixed (`25b9f9b`) |
| R6-22 | low | `js-dbus-connection.cpp` (`managedObjectsUnder`), `buildIntrospectXml` | `GetManagedObjects` misses what another `DBusConnection` exported on the same bus, which the documentation calls the same connection. `Introspect` lists ObjectManager twice and no child nodes, so `busctl tree` ends at the root. | fixed (`25b9f9b`) |
| R6-23 | low | `lib/qt-bindings/dbus` | Dead: `m_completed`, three empty `.moc` includes, comments about a scalar-only version 1. A `DBusObject` whose `path` changes after completion keeps the old one without a warning (code trace). | fixed (`25b9f9b`) |
| R7-1 | critical | `js-gatt-server.cpp`, `js-gatt-elements.cpp` | The served tree keeps bare pointers. A service or characteristic of a registered `GattServer` that a script destroys leaves them behind, and BlueZ's next read ends the process (SIGSEGV). A `push()` into `services` or `characteristics` from a script stores a null, with the same end at registration. A call with other argument types than BlueZ's (`ReadValue` with a struct) crashes in libdbus. | fixed (`f80cd63`): children leave their list when they go, weak pointers, signatures checked |
| R7-2 | critical | `rtt-backend-jlink.cpp` (`tick`) | A data handler that asks the session for a channel changes the list being walked: use after free (AddressSanitizer), and the DLL is asked for a channel number out of freed memory. | fixed (`f80cd63`) |
| R7-3 | high | `js-le-phy.cpp` (`read`) | Other events are delivered while `read()` waits. An `updated` handler that changes `adapter` ends the process, one that calls `read()` takes away the answer of the outer one. | fixed (`f80cd63`): held back until `read()` is done |
| R7-4 | high | `js-low-energy-service.cpp` (`descHandle`, `charHandle`) | Handles are kept by UUID per service. Every characteristic of a service gets the first one's CCCD, so notifications are switched on for the wrong characteristic, and `descriptorWritten` reports success. Of two characteristics with one UUID (HID reports) only the first can be reached. | fixed (`a6b0081`) |
| R7-5 | high | `js-low-energy-service.h` (`writeCharacteristic`, `writeDescriptor`) | A typed array, a `DataView`, a number and `null` are written as an empty value, `[300, -1, "x"]` as 44, 255, 0. No error. The same for every `QByteArray` parameter: see slice 8 below. | fixed (`a6b0081`) |
| R7-6 | high | `js-low-energy-controller.cpp` (`createServiceObject`) | After a reconnect the controller returns the service object of the old link, which is dead (`OperationError`). A script must make a new controller; nothing says so. | fixed (`a6b0081`) |
| R7-7 | high | `rtt-backend-jlink.cpp` (`open`) | The answer to `serialNumber` is ignored: with that probe absent, the session opens any other one and reads the wrong board. `interface: RttSession.JTAG` selects SWD, as does any unknown name; an unknown `speed` means automatic. | fixed (`a6b0081`) |
| R7-8 | medium | `js-low-energy-descriptor.h` | A descriptor handle has no properties: `uuid`, `name`, `value` and `valid` are `undefined` in a script. | fixed (`a6b0081`) |
| R7-9 | medium | `js-bluetooth-discovery-agent.cpp` (`start`) | `start(0)` starts nothing and keeps the process forever. | fixed (`a6b0081`) |
| R7-10 | medium | `js-bluetooth-discovery-agent.cpp` (`handleFor`) | A handle per address is kept until the agent goes, also over a restarted scan. Phones change theirs all the time: 0.75 KiB each, 43 MB after 56,000. | fixed (`a6b0081`) |
| R7-11 | medium | `js-gatt-elements.cpp` (`WriteValue`) | A `prepare-authorize` request, which only asks, is stored as a write, and the script cannot tell it from one. A handler that throws accepts the write or the read. | fixed (`a6b0081`) |
| R7-12 | medium | `js-pairing-agent.cpp` (`acceptReply`, `passkeyReply`) | As R6-13: `resolve(null)`, `resolve(0)`, `resolve("")`, `resolve("no")` accept a pairing. `resolve(true)` answers a passkey request with 000001, `resolve(false)` with 000000. | fixed (`a6b0081`) |
| R7-13 | medium | `js-bluez-request.cpp` (`reject`) | As R6-6: a name that is no D-Bus error name (`reject("not permitted")`) is never sent, and BlueZ waits for its whole timeout. | fixed (`a6b0081`) |
| R7-14 | medium | `js-bluez-object.cpp`, `js-gatt-server.cpp` | When bluetoothd restarts, `notifying` and `connections` keep the state of the old one. The next subscription and the next connection of the same device are not reported. | fixed (`a6b0081`) |
| R7-15 | medium | `js-bluez-object.cpp` (`setAdapter`) | With `adapter` changed while registered, `active = false` goes to the new adapter: the old one goes on advertising, with its object gone. | fixed (`a6b0081`) |
| R7-16 | medium | `rtt-backend-tcp.cpp` (`onSocketDown`) | The first channel that closes drops what the others still have to read. When openocd ends, the last log lines are lost (19 of 20 runs). | fixed (`a6b0081`) |
| R7-17 | medium | `rtt-backend-jlink.cpp` (`write`) | The target's buffer (16 bytes for a Zephyr shell) cuts a longer line: 15 of 40 bytes are written, the rest is dropped, line end included. `examples/rtt-cli.js` does not look at the count. | fixed (`a6b0081`) |
| R7-18 | medium | `rtt-backend-jlink.cpp` (`tick`) | A channel that always fails next to one that works is never fatal: the good one resets the count, and a warning comes with every poll (33 a second). | fixed (`a6b0081`) |
| R7-19 | medium | `ble-frames.js` (`Decoder.push`) | Chunks without payload are kept and not counted: 300,000 of them take 76 MB, from a device that has not identified itself. | fixed (`a6b0081`) |
| R7-20 | low | `js-rtt-session.cpp`, `rtt-backend-jlink.cpp` | `pollInterval` has no effect while the session is open. Above 100 ms the idle poll gets faster instead of slower. `opened` comes after `closed` when a script closes at once. A `libraryPath` other than the loaded one is ignored without a word (code trace). | fixed (`a6b0081`) |
| R7-21 | low | `js-rtt-channel.cpp` (`write`) | Refuses a typed array. | fixed (`a6b0081`) |
| R7-22 | low | `js-le-phy.cpp` | A refused request names the wrong device when several are open. `updated` for a change the peer started has no address; an address stays with a handle that was given to another link (code trace). After the adapter was unplugged the element stays dead (code trace). An unknown coding means any. Not in the documentation. | fixed (`a6b0081`) |
| R7-23 | low | `js-bluetooth-factory.cpp`, `js-bluetooth-discovery-agent.cpp` | An adapter address that is none (`"garbage"`) means the default adapter. From QML `Bluetooth.central(null)` returns null without the `TypeError`. | fixed (`a6b0081`) |
| R7-24 | low | `js-bluez-object.cpp`, `js-gatt-server.cpp`, `js-pairing-agent.cpp`, `js-le-advertisement.cpp` | `bus: "sesion"` means the system bus. `capability`, `defaultAgent` and the GATT tree can be changed while registered without effect or word. A device that was connected before the server registered is not in `connections`. One characteristic can sit in two services. The key `"010"` is company 8. A refused advertisement leaks 0.5 KiB. A Release during an unregister can end a registration made meanwhile (code trace). | fixed (`a6b0081`) |
| R7-25 | low | `lib/qt-bindings/bluetooth` | Dead: seven empty `.moc` includes (a build warning each), comments that no longer hold. | fixed (`a6b0081`) |
| R8-1 | critical | `js-text-stream.h` | The stream makes the device its child. When the stream is collected, the file is deleted under a script that still uses it (`f.write` is "not a function", after one line in a loop). With two streams on one file, or a file that is destroyed first, the next call reads freed memory: segmentation fault. | fixed (`a0e666b`) |
| R8-2 | critical | `js-file.h`, `js-temporary-file.h`, `js-serial-port.h`, `js-text-stream.h` | A number ends the process: `read(1e12)` and `readLine(1e12)` abort in the allocator, `setEncoding(9)` reads past a table. | fixed (`a0e666b`) |
| R8-3 | critical | `js-message-authentication-code.h`, `js-cryptographic-hash.h` | A typed array as key counts as an empty key, as data as nothing: the code is one that anybody can make. The same for `null`, `undefined` and numbers. The serve hosts use a string key and are not affected. | fixed (`a0e666b`) |
| R8-4 | high | `js-sql-database.cpp` | A second `QSqlDatabase` with the name of an earlier one loses its connection when the earlier one is collected: "Driver not loaded". | fixed (`460ac92`) |
| R8-5 | high | `js-sql-query.cpp` | A query is a child of its database, so it is never collected: 5 KB each, 25 MB for 5,000 inserts with a query each. A `SELECT` that was not read to its end keeps its lock: another connection gets "database is locked". And a query whose database was dropped by the script goes with it. | fixed (`460ac92`) |
| R8-6 | high | `js-sql-query.cpp` (`bindValue`, `addBindValue`) | A typed array, an array, an object or a function is stored as an empty text. A placeholder without its colon, or one that is not in the statement, binds nothing, and the column becomes `NULL`. No error in any of these. | fixed (`460ac92`) |
| R8-7 | high | all bindings with a `QByteArray` parameter | As R8-3 for the rest: `write(typedArray)` of `QFile`, `QSaveFile`, `QTemporaryFile`, `QProcess`, `QSerialPort`, `QTcpSocket` and others writes nothing and returns 0; `QDataStream`, `QXmlStreamReader`, `post()`, `Bytes.toHex()` take it as empty. | fixed (`460ac92`) |
| R8-8 | high | `js-settings.h` (`setValue`) | An array or an object is written in a form that cannot be read back. `value()` returns it until the process ends, `undefined` after that; `status()` stays 0. | fixed (`460ac92`) |
| R8-9 | high | `js-process.h` | Not pinned while it runs: a process whose object the script dropped is killed by the next garbage collection. | fixed (`460ac92`) |
| R8-10 | high | `js-serial-port.cpp` | When the device goes, there is no `errorOccurred`; the process takes half a CPU from then on, and a `write()` starts `errorOccurred` without end. Seen with a pseudo terminal, not checked with a USB adapter. | fixed (`460ac92`) |
| R8-11 | medium | `js-file-system-watcher.cpp` | `new QFileSystemWatcher([path])` is not pinned (a constructor cannot do it): it is collected and reports nothing. | fixed (`460ac92`) |
| R8-12 | medium | `js-file-system-watcher.cpp` | A watched file that is deleted or replaced is no longer watched, but the process never ends. | fixed (`460ac92`) |
| R8-13 | medium | `js-timer.cpp` | `start(-1)`, `start(3e9)` and a negative `interval` on a running timer: it never fires, and the process never ends. | fixed (`460ac92`) |
| R8-14 | medium | `js-cryptographic-hash.h`, `js-message-authentication-code.h` | A misspelt algorithm (`QCryptographicHash.SHA256`) is `undefined` and means MD4. An unknown number gives an empty result. | fixed (`460ac92`) |
| R8-15 | medium | bindings that return `QByteArray` | An empty result reaches the script as a detached buffer: `new Uint8Array(f.readAll())` of an empty file throws "Type error". The same for an HTTP body, a WebSocket message, a D-Bus `ay`, a UDP datagram and a value read over Bluetooth. V4 quirk #44. | fixed (`460ac92`) |
| R8-16 | medium | `js-data-stream.h` (`readBytes`) | Allocates the length first: a message of 4 bytes that names 1.5 GB takes 1.5 GB. Past the end the result is filled with zeros. | fixed (`460ac92`) |
| R8-17 | medium | `js-process.h` | `setEnvironment({})` empties the environment, its comment says it is inherited; a `null` value sets an empty variable. `startDetached()` ignores the working directory and the output files that were set. `start(program)` without a list throws. | fixed (`460ac92`) |
| R8-18 | medium | `js-settings.h` | `new QSettings("Org", "App")`, Qt's main form, writes a file `Org` into the current directory. With one argument it is ignored. | fixed (`460ac92`) |
| R8-19 | medium | `js-command-line-parser.cpp` | `process()` and `showHelp()` end the script only from the top level. In a timer, a signal handler or a `then()` the help is printed and the script goes on. | fixed (`460ac92`) |
| R8-20 | low | `js-sql-query.cpp` | A whole number above 2^31 is bound as a floating point one: a timestamp in a text column becomes `1766700000000.0`. | fixed (`460ac92`) |
| R8-21 | low | `js-serial-port.h`, `js-process.h` | No `canReadLine()`, and none of the reading functions on `QProcess`: a line that arrives in two pieces is read as two. | fixed (`460ac92`) |
| R8-22 | low | `js-xml-stream.h` (`attributes`) | `href` and `x:href` get the same key, one is lost. | fixed (`460ac92`) |
| R8-23 | low | `js-file-info.h` | Keeps what it read first, as Qt does, but there is no `refresh()`. | fixed (`460ac92`) |
| R8-24 | low | `js-command-line-parser.cpp` | `process()` without an argument takes the script's own name as the first positional argument. | fixed (`460ac92`) |
| R8-25 | low | docs, comments, `lib/qt-bindings` | `Process { program; args }`, `FileSystemWatcher { paths }` and a creatable `SqlQuery` in QML are documented and do not exist; `CLAUDE.md` says `Process` retains the tracker. `QDateTime.addDays()` and the like change the object and return nothing, unlike Qt, undocumented. Two enums of `QUrl` nothing takes; comments on enums that no longer hold; twelve empty `.cpp` files. | fixed (`460ac92`) |
| R8-26 | critical | `js-sql-query.cpp` (`bindValue`, `execBatch`) | Found while fixing R8-6: `bindValue(-1, x)` and `execBatch()` with arrays of different lengths read outside a list in Qt: segmentation fault. | fixed (`460ac92`) |
| R9-1 | medium | `lib/tui/terminal/telnet-ansi-tty.h` (`handleSub`) | Found with slice 3: the window size of a telnet client is read as six bytes, but RFC 1073 has five and a real client (`busybox telnet`) sends five. It is ignored, so the screen stays 80x24. `tui-telnet.qml` and `serve-client-telnet.js` send the wrong form too. | fixed (`cea5cf3`) |
| R9-2 | critical | `cell-buffer.cpp` (`resize`), `tui-terminal.cpp` (`termSize`) | A client of `--serve` names its window size in the handshake, a resize or over telnet: 65536 x 65536 overflows the product, the painter writes outside the buffer; 30000 x 30000 asks for 14 GB. Either way the host dies, with the sessions of all clients. On `tcp://` without any login. | fixed (`20f1bb4`) |
| R9-3 | critical | `ansi-emitter.cpp`, `vt-parser.cpp` (`putChar`) | A device stream shown in the `Terminal` widget can send escape sequences to the terminal of the user: ESC in an overlong UTF-8 form (`C0 9B`) and C1 controls (`C2 9B`) count as text, go into a cell and out again as they are. `C0 9B` and `]52;c;...` writes the clipboard. | fixed (`20f1bb4`) |
| R9-4 | high | `tui-terminal.cpp` (`log`) | `InlineRegion.log()` loses lines of a message with several: with a region of 3, only the first of three lines is left, and of five the last two are gone. The region is drawn over them. | fixed (`cea5cf3`) |
| R9-5 | high | `local-ansi-tty.cpp` (`onStdinReady`) | When stdin is at its end (`qorejs app.qml < /dev/null`, a pipe that is through), the process takes a whole CPU for as long as it runs. | fixed (`cea5cf3`) |
| R9-6 | high | `key-parser.cpp` (`dispatchCsi`) | `Home` and `End` do nothing on the Linux console, in tmux, screen and PuTTY (`ESC[1~`, `ESC[4~`; rxvt sends 7 and 8). On the Linux console `F1` to `F5` type the letters A to E. | fixed (`cea5cf3`) |
| R9-7 | high | `unicode-width.cpp` | `wcwidth()` depends on the locale, its comment says it does not. On a system without locale files, as Buildroot makes by default, every character that is not ASCII is shown as `?`. Seen with an empty `/usr/lib/locale`. | fixed (`cea5cf3`) |
| R9-8 | high | `raw-mode.cpp` (`installHooksOnce`) | A screen takes `SIGTERM`, `SIGINT` and `SIGHUP` away from `onSignal()`: a handler set before the screen starts never runs, the process ends by the signal. It also catches `SIGHUP` under `nohup`. | fixed (`cea5cf3`) |
| R9-9 | medium | `local-ansi-tty.cpp` (`write`) | One `write()` for a whole frame, whatever it returns. A signal during a frame, or a terminal another program left non-blocking, cuts it off, and the lines stay wrong until their content changes. 14 of 60 lines on a slow terminal. | fixed (`cea5cf3`) |
| R9-10 | medium | `tui-terminal.cpp` (`onTtyData`) | The 50 ms timer for a single `Escape` is not started anew: of 40 arrow keys that came in two pieces, 20 were taken for `Escape`, `[` and `A`. A held key over a slow line closes the dialog. | fixed (`cea5cf3`) |
| R9-11 | medium | `telnet-ansi-tty.h` (`processRx`) | A subnegotiation without an end is kept without limit, and searched from its start with every read: 120 MB in 4 s, at a whole CPU, before any login. | fixed (`cea5cf3`) |
| R9-12 | medium | `telnet-ansi-tty.h` (`handleCmd`) | The terminal type is never asked for (RFC 1091 needs `SB TTYPE SEND`), so no client names it: telnet always has 16 colors. | fixed (`cea5cf3`) |
| R9-13 | medium | `cell-buffer.cpp`, `ansi-emitter.cpp` | Half a wide character: a popup over CJK text or emoji moves the rest of the line by a column, and when it closes, the characters at its edges stay away. | fixed (`cea5cf3`) |
| R9-14 | medium | `ansi-emitter.cpp` (`quantize16`) | With 16 colors a dark gray becomes black, so it cannot be seen on a dark background: `#7f7f7f`, `#666666`, and bright black of a device log. The normal colors of a log come out as the bright ones. | fixed (`cea5cf3`) |
| R9-15 | medium | `key-parser.cpp` | Lost keys: `Alt+Backspace`, `Alt` with a letter that is not ASCII, `Ctrl+Space`, `Ctrl+\`, `Ctrl+]`, `Ctrl+_`, arrows as `ESC O A`. After `Alt+O` or `Alt+[` the next key is lost, too. | fixed (`cea5cf3`) |
| R9-16 | medium | `vt-parser.cpp` (`resize`) | A `Terminal` that gets lower loses its last lines, the prompt with them. A resize while a program like `less` runs erases the screen that comes back after it. | fixed (`cea5cf3`) |
| R9-17 | medium | `vt-parser.cpp` (`dispatchEsc`, `enterAltScreen`) | A reset (`ESC c`) keeps the scroll region and the alternate screen, so it does not repair a terminal a program left behind. `ESC 7` in a full-screen program overwrites the cursor position of the shell. | fixed (`cea5cf3`) |
| R9-18 | medium | `auto-ansi-tty.h`, `serve-host.js` | A client that sends its handshake later than a second after the connection is taken for telnet, on `ws://` too, where telnet cannot be: over a slow link `--remote-ui` never gets a picture. | fixed (`cea5cf3`) |
| R9-19 | low | `vt-parser.cpp` | Sequences read wrongly: `ESC ( 0` eats the next letter; `ESC[4:3m`, `ESC[38:2:...m` and `ESC[<u` leave text behind; `ESC[;5H` goes to line 5; overlong and invalid UTF-8 counts as text; CAN does not end a sequence; color 999 is accepted; erasing ignores the background color. | fixed (`cea5cf3`) |
| R9-20 | low | `vt-parser.cpp` (`putChar`) | A wide character takes one cell, a combining one too: the rest of the line, and what is beside the widget, moves by a column. The header calls it deferred. | fixed (`cea5cf3`) |
| R9-21 | low | `key-parser.cpp` (`dispatchMouse`), `tui-terminal.cpp` | Sideways scrolling counts as scrolling down, the side buttons as a left click. Of keys and clicks that come in one read, the keys are always first. | fixed (`cea5cf3`) |
| R9-22 | high | `key.h`, `input.cpp`, `textedit.cpp` | The special keys have numbers of characters, from 0x1000 up. So `Input` and `TextEdit` take no character beyond them: `€`, Chinese, Japanese and emoji cannot be typed at all, and the Myanmar letters U+1000 to U+101C work as `Escape`, `Enter`, `F1` and so on. | fixed (`cea5cf3`) |
| R9-23 | low | `telnet-ansi-tty.h` | CR LF is `Enter` and `Ctrl+J`; a 255 inside a subnegotiation (a window of 255 columns) is not unescaped; every `DO ECHO` is answered with another `WILL`; an interrupt (`IAC IP`) is dropped. | fixed (`cea5cf3`) |
| R9-24 | low | several | Child processes inherit the pipe for window sizes; `StreamTty` goes on reading after a protocol error; a parameter of 16 digits overflows; the parameters are parsed in two copies; `input/tui-keys.cpp` is empty; comments that no longer hold (planned classes, `src/tui`). | fixed (`cea5cf3`) |
| R10-1 | critical | `tui-repeater.cpp` (`clearDelegates`) | A delegate of a `Repeater` whose handler changes the `model` (a "remove" button in a row) ends the process: the delegates are deleted at once, inside their own handler, and Qt aborts over that. A delegate that changes the model while it is created leaves delegates of both. | fixed (`7fa0168`) |
| R10-2 | critical | `tui-item.cpp` (`insertChild`, `appendData`, `syncYogaChildren`) | A layout node has a measure function or children, and Yoga aborts the process over both. `Item { contentWidth: 9; Label {} }`, which the docs allow, does that, and so does `adopt()` into a `Label`, `Button`, `List` or any other widget that measures itself. | fixed (`7fa0168`) |
| R10-3 | critical | `tui-item.h` (`m_theme`, `m_skin`), `tui-skin.h` (`m_base`, `components`), `tui-repeater.h` (`m_delegate`) | Raw pointers to objects a script may own. `screen.theme = component.createObject(null)` works until the next garbage collection, then every frame reads freed memory. The same with `destroy()`. | fixed (`7fa0168`) |
| R10-4 | high | `tui-item.cpp` (`adopt`, `childEvent`, `~TuiItem`) | An item that moves to another one stays in the list of the first: drawn by both, freed memory after `destroy()`, or an abort in Yoga. `adopt()` of an item that contains the adopter never returns. A destroyed item stays on the screen until something else changes. | fixed (`7fa0168`) |
| R10-5 | medium | `tui-repeater.cpp`, `tui-item.cpp` (`instantiateSkinAppearance`) | Every instance leaves its `QQmlContext` behind, about 1 kB each: a `Repeater` that follows changing data grows for ever (10 MB in 1000 changes of 20 rows), a widget with a skin does too. | fixed (`7fa0168`) |
| R10-6 | high | `tui-screen-base.cpp` (`itemAt`, `dispatchMouseEvent`) | In a `ScrollView` a click hits the wrong item, or none, unless the view is at the top left of the screen and not scrolled: the position on the screen is compared with positions in the content. An `Input` in one puts its cursor in the wrong place. | fixed (`d7ac4a1`) |
| R10-7 | high | `tui-item.cpp` (`wheelEvent`) | With `Screen.Implicit` the wheel over a `ScrollView` does nothing: whatever is in the view takes the event, although it does nothing with it. The docs promise that it scrolls. | fixed (`d7ac4a1`) |
| R10-8 | high | `tui-layout.cpp` (`TuiStack`) | `Stack { currentIndex: 1; … }` shows no page: the value is clamped to the pages there are, and there are none yet when it is set (a binding works). A `Repeater` counts as a page, a `Popup` too, and a closed one becomes visible with its number. `countChanged` does not come when a page goes. | fixed (`d7ac4a1`) |
| R10-9 | high | `tui-item.cpp` (`setVisible`, `setFocus`), `tui-screen-base.cpp` | Keys go to widgets that are not there: after a change of the `Stack` page, or when a container is hidden, `Enter` still presses the button on the old page. So it does when the hidden item is the only one with focus, with `focus = false`, and with `focus = true` on a hidden item. The other way round no item has the focus after the one that had it is destroyed, also when a `Repeater` makes its delegates anew. | fixed (`d7ac4a1`) |
| R10-10 | high | `tui-screen-base.cpp` (`requestFocus`, `removeOverlay`, `topModalOverlay`, both dispatchers) | A modal `Popup` does not keep input to itself: `focus = true` on an item behind it moves the focus there; so does closing the lower one of two popups; a non-modal one on top (a "Saved" note) lets clicks through to everything; keys and clicks its content does not take go on to the items the `Popup` is declared in. | fixed (`d7ac4a1`) |
| R10-11 | medium | `tui-screen-base.cpp` (`addOverlay`, `itemAt`, `dispatchKeyEvent`) | A non-modal `Popup` takes the focus also when nothing in it can have it: what the user types while a note is shown is lost. The docs say the background keeps input. Its own buttons cannot be clicked if something else is behind it. `Escape` does not reach the dialog below it. | fixed (`d7ac4a1`) |
| R10-12 | low | `tui-popup.cpp` | A `Popup` that is opened again in its `onOpenChanged` is `open` but not shown. One that gets into the tree when it is open already is never shown. One that is destroyed open does not give the focus back. One in a hidden container takes all input and is not visible. | fixed (`d7ac4a1`) |
| R10-13 | high | `tui-item.cpp` (`scheduleRender`, `findScreen`) | Nothing that changes on the `Screen` itself is drawn until something else changes: another `theme` or a change in it, `padding`, an item created in or removed from the `Screen`. `requestRender()` on it does nothing. | fixed (`d7ac4a1`) |
| R10-14 | medium | `tui-item.cpp` (`applyAttachedProps`) | `Tui.*` properties cannot be taken back: after `Tui.fillWidth: false`, `Tui.preferredWidth: 0`, `Tui.leftMargin: 0` or `Tui.flexGrow: -1` the old value stays in the layout. `Tui.fillWidth` across the parent's direction does nothing if the parent has another `alignItems` than stretch, or the item a `width`. `RowReverse` counts as a column. | fixed (`d7ac4a1`) |
| R10-15 | medium | `tui-layout.cpp` (`TuiGrid`) | A `Grid` with `spacing` has one column less: each is a full third of the width and the gaps come on top. The example in the docs, 3 columns, shows 2. | fixed (`d7ac4a1`) |
| R10-16 | medium | `tui-layout.{h,cpp}`, `tui-item.cpp` (`setBorder`, `applyFlexStyle`) | `Hbox { flexWrap: Tui.Wrap }` is a column: `Hbox`, `Vbox` and `Grid` have own copies of the layout properties, and the ones of `Item` overwrite them. With a border, `padding` is ignored at creation and wins later on: the content is drawn over the box, or the box is gone. `border: false` takes the padding away. | fixed (`d7ac4a1`) |
| R10-17 | medium | `tui-inline-region.cpp` | `columns` and `rows` do not signal a change of the window. A region that had to shrink stays small when the window is large again. A larger `regionHeight` is drawn only at the next other change, and then over the lines above the region, which are lost. | fixed (`d7ac4a1`) |
| R10-18 | medium | `tui-screen-base.cpp` (`setMouseMode`) | A served document that uses the mouse switches mouse reports on in the terminal the server was started from, for good: after the server ends, every click there types characters. It never gets the mouse itself: the bytes for its client go out before the handshake and are lost. The same bytes go into the file when the output is redirected. | fixed (`d7ac4a1`) |
| R10-19 | medium | `tui-item.cpp` (`applyLayoutResults`, `setX`) | `width`, `height`, `x` and `y` change without a signal, so `text: box.width` stays 0 for ever. An `x` or `y` that happens to be the item's place on the screen is ignored. | fixed (`d7ac4a1`) |
| R10-20 | medium | `tui-item.cpp` (`resolveSkin`, `componentComplete`) | The way the docs give to keep one widget's own look in a skinned tree, `Component { Button {} }`, shows nothing at all. An item created without a parent and adopted later has no skin. | fixed (`d7ac4a1`) |
| R10-21 | low | `tui-painter.cpp` (`text`), `tui-item.cpp` (`mapToStyle`, `cursorInfo`), `tui-theme.cpp` (`parseMap`) | A text that starts left of its item is drawn over the neighbour, against the docs. `resolveMuted({ attrs: 1 })` gives black on black, a color as text (`"#ff0000"`) is black, a wrong theme name says nothing. A cursor at column -1 is shown in the first column. | fixed (`d7ac4a1`) |
| R10-22 | low | `tui-item.cpp` (`setFocus`) | A script cannot move the focus to an item with `focus: true`: setting it again does nothing, and there is no `forceActiveFocus()` as in QtQuick. | fixed (`d7ac4a1`) |
| R10-23 | critical | `tui-repeater.cpp`, `tui-item.cpp` (`instantiateSkinAppearance`) | A `delegate` or a skin entry made with `Qt.createComponent(file)` crashes the process: such a component has no context of its own, and one is made from a null pointer. With a skin of that kind the process also crashes when it ends with the screen open. | fixed (`7fa0168`) |
| R11-1 | medium | `widgets/tui-terminal-view.cpp` (`wheelEvent`, `keyEvent`) | Found with slice 9: paging back is turned around. `Shift+PgUp` and the wheel up do nothing, `Shift+PgDn` and the wheel down go into the history. | fixed (slice 11 batch) |
| R11-2 | low | `widgets/tui-terminal-view.cpp` (`rowText`) | Found with slice 9: "one displayed row as text" has the spaces on its left cut off, so an indented line cannot be told from one that is not. | fixed (slice 11 batch) |
| R11-3 | critical | `widgets/radio.h` (`m_set`) | Found with slice 10: a `RadioButton` keeps a raw pointer to its `RadioSet`, also after it moved to another item. When the set is destroyed then, the next frame crashes the process. | fixed (`6189075`) |
| R11-4 | medium | `widgets/viewport.cpp` (`paintSubTree`) | Found with slice 10: in a `ScrollView` a box with `border: true` has no border, and a `Popup` that is declared in one is drawn in its content too, where it moves with the scrolling. | fixed (slice 11 batch) |
| R11-5 | high | `list.cpp`, `selectionlist.cpp`, `table.cpp`, `tree.cpp`, `radio.cpp` (`setCurrentIndex`) | `List { model: ["a", "b"]; currentIndex: 1 }` starts at 0: the engine sets plain values first, and the index is clamped to a model that is not there yet. All five widgets; a bound index sometimes works. | fixed (slice 11 batch) |
| R11-6 | high | `input.cpp`, `lib/tui-qml/Input.qml` | `Input` counts one cell for each character. With wide ones (Chinese, Japanese, emoji) the cursor stands in the middle of the text, a click sets the wrong position, and a text that is wider than the field does not scroll. | fixed (slice 11 batch) |
| R11-7 | high | `list.cpp`, `selectionlist.cpp`, `table.cpp`, `tree.cpp`, `textedit.cpp` (`ensureVisible`) | The scroll position is only looked at when the index changes. When the window or the widget gets lower, the current row (in a `TextEdit` the cursor) is out of view. When a scrolled list gets fewer rows, only the last one is shown, with room for all; the same when the widget gets higher. | fixed (slice 11 batch) |
| R11-8 | high | `textedit.cpp` | A `TextEdit` does not scroll sideways: what is typed beyond the right edge is not shown, and the cursor is gone. Not in the docs. | fixed (slice 11 batch) |
| R11-9 | medium | all widgets that draw (`paint`, `mousePressEvent`, `cursorInfo`) | `border: true`, which the docs give for every widget, covers the first row and column of its content: `Label` and `Input` show nothing, a `List` starts with its second row, never shows its last one, and a click hits the row below. `padding` on a widget takes room but the content does not move. | fixed (slice 11 batch) |
| R11-10 | medium | `viewport.cpp` (`setScrollY`, `clampScroll`) | `scrollY` is clamped to the content of the last frame. A start value is lost, and adding lines and scrolling to the end in one go, as a log does, stops at the old end. `scrollYChanged` comes when nothing changed (Down at the end), and not when shorter content moves it. | fixed (slice 11 batch) |
| R11-11 | medium | `label.cpp` (`sizeLabel`, `paint`) | The docs say `text` honors `\n`. Without `wrap` a `Label` is one row and draws `one?two`. | fixed (slice 11 batch) |
| R11-12 | medium | `label.cpp` (`setLineCount`) | `lineCountChanged` is sent in the middle of the layout. What its handler changes in the tree is drawn with old places, one text over the other. | fixed (slice 11 batch) |
| R11-13 | medium | `input.cpp`, `textedit.cpp` (`keyEvent`) | In overwrite mode a letter typed on an emoji replaces half of it and leaves invalid text; an emoji replaces two letters. An emoji also gets past `maximumLength`. | fixed (slice 11 batch) |
| R11-14 | medium | `radio.cpp` | A `RadioSet` whose buttons change (`Repeater`, `destroy()`) loses its selection: nothing is checked, but `currentIndex` stays and `currentValue` names a button that is not. `changed()` is for changes by the user, but comes for `currentIndex = 1` in a script too. | fixed (slice 11 batch) |
| R11-15 | medium | `tree.cpp` (`afterStructureChange`, `setModel`) | `expand()` or `collapse()` of a node above the cursor puts the cursor on another node, without a signal for `currentNode`. The same model assigned again closes all branches. What is deeper than 100 levels is left out without a word. | fixed (slice 11 batch) |
| R11-16 | medium | `lib/tui-qml`, the C++ appearances in `progress.cpp` and `list.cpp` | The docs say the two skins render identically. `DefaultSkin` knows no `wrap` and no `\n` (`Label`), draws a `Progress` 10 cells wide whatever its width, shows `[obje` for a styled `Table` cell and drops emoji there, keeps the old width of a `Tree`, and drops the attributes of the base role in a selected row. A widget with children: `Progress` is cut to 10 cells, `List` has no highlight. | fixed (slice 11 batch) |
| R11-17 | medium | `textedit.cpp` (`acceptsTab`), `docs/tui/06-text-input.md` | Tab does not leave a `TextEdit` with `readOnly: true`, and does nothing there either. The docs say an arrow at a boundary leaves the widget; it never does, only Shift+Tab. | fixed (slice 11 batch) |
| R11-18 | medium | `button.cpp`, `checkbox.cpp`, `radio.cpp` and the lists (`mousePressEvent`) | Every mouse button presses a widget: a right click on a `Button` is `clicked()`, a middle click (paste in most terminals) toggles a `Checkbox`. | fixed (slice 11 batch) |
| R11-19 | medium | `scrollview.cpp`, `tui-screen-base.cpp` | The docs say scrolling brings the widget with the focus into view. Nothing does: Tab gives the focus to a widget below the edge of a `ScrollView`, and it stays out of view. The docs also say Tab passes over what is not in view; only the arrows do. | fixed (slice 11 batch) |
| R11-20 | medium | `canvas.cpp`, `docs/tui/07-scrolling-and-clipping.md` | What was drawn into a `Canvas` is gone when its size changes, so at every change of the window. `fg` and `bg` do nothing. The example in the docs, `drawCell(0, 0, "*")`, draws nothing: the character is a number. | fixed (slice 11 batch) |
| R11-21 | medium | `tui-terminal-view.cpp` | `Terminal.write()` drops a typed array without a word. Ctrl, Alt and Shift are lost on Delete, Insert, PgUp, PgDn and F1 to F12. While the user looks at the history, every new line moves it on. | fixed (slice 11 batch) |
| R11-22 | low | `viewport.cpp` (`paint`) | The content size is not limited: `contentWidth: 70000; contentHeight: 70000` crashes the process. | fixed (slice 11 batch) |
| R11-23 | low | `selectionlist.cpp` (`setModel`) | A new model of the same length changes `selectedItems` without `selectionChanged`. | fixed (slice 11 batch) |
| R11-24 | low | `spinner.cpp` | A `Spinner` that is not visible keeps drawing frames, 12 in a second. Without unicode it still draws braille characters, all other widgets have a plain form. | fixed (slice 11 batch) |
| R11-25 | low | several widgets | `[fg=#f00]` in `markup` is a dark green instead of red. `wrap` drops the indentation of a paragraph. A `Button` without a text takes four cells and draws nothing, a `Checkbox` takes one more than it draws. `TextEdit`: the CR of a CR LF text is a `?`, Up and Down forget the column over a short line. After Backspace an `Input` hides text that would fit. A click on a `Tree` whose handler replaces the model reads a row that is gone. Out-of-date comments; `Hbox`, `Vbox` and `Stack` in `DefaultSkin` are never asked for. | fixed (slice 11 batch) |
| R12-1 | critical | `qore-fs.cpp` (`removeTree`) | `Fs.removeTree("")`, also with an `undefined`, removes everything in the working directory and returns true. With a link to a directory it empties that directory. For a file it returns true and removes nothing. | fixed (`89dc716`) |
| R12-2 | critical | `qore-crypto.cpp` | `Crypto` is documented for tokens but was a Mersenne Twister: from 624 numbers seen, all later ones were predicted in a test. `--serve-web` makes its session ids and its cookie key with it. | fixed (`89dc716`) |
| R12-3 | critical | `log-core.cpp` (`instance`) | The logger is destroyed at the end of the process while messages still come. With a `NetworkBackend` whose host name does not resolve, every exit is a crash with exit code 139 instead of the one of the script. | fixed (`89dc716`) |
| R12-4 | high | `network-backend.cpp` | The backend logs warnings about itself and then has to send them: with a collector that is not reachable, a wrong `facility`, or `listen` with `udp`, one record starts an endless loop of warnings on stderr and in the ring (4096 in half a second). | fixed (`31cf94a`) |
| R12-5 | high | `network-backend.cpp`, `log-core.cpp` (`flushNow`) | The last records before `exit()` never reach a TCP collector: 0 of 20, also with the connection open. The reason why a script ended is just such a record. | fixed (`31cf94a`) |
| R12-6 | high | `log-core.cpp` (`setRules`) | Qt applies rules in their order, but they are merged in a hash with a random one: with `*.debug=false` and then `net.debug=true`, `net` was on in 18 of 24 runs and off in the others. | fixed (`31cf94a`) |
| R12-7 | high | `tui-screen-base.cpp` (`tuiMessageHandler`) | While an `InlineRegion` is open, no record gets to `Log`: nothing in `Log.history()`, in a file backend or at a collector, only in the scrollback. | fixed (`31cf94a`) |
| R12-8 | high | `tui-screen-base.cpp` (destructor) | An `InlineRegion` that goes puts back the message handler from before it, over one installed since. In `qoreml` logging is dead from then on, and `repl.evaluateLogged()` returns no output any more. | fixed (`31cf94a`) |
| R12-9 | high | `LogView.qml` (`_color`) | Errors, warnings and debug records are black: 1, 3 and 8 are meant as terminal colors, but are RGB values. On a dark terminal the errors are the lines that cannot be read. | fixed (`31cf94a`) |
| R12-10 | high | `log-callback-backend.cpp` | A record logged in the callback is given to the callback again, without end (32,000 calls in 0.3 s). The docs say it is skipped; the guard only works for a nested drain. | fixed (`31cf94a`) |
| R12-11 | high | `network-backend.cpp` (`onClientData`, `emitRecord`) | In `listen` mode, anybody who can connect can use up the memory: a line without an end is kept (350 MB in two seconds), and so is all that a client does not read. | fixed (`31cf94a`) |
| R12-12 | medium | `LogView.qml` (`refresh`) | One row is reckoned for each record. With a message of several lines, such as a hexdump, the last rows cannot be reached. Worse since slice 11, where a `\n` became a new row. | fixed (`31cf94a`) |
| R12-13 | medium | `LogView.qml` (`refresh`, `Repeater`) | Each new record makes all rows anew: 23 ms with 1000 records and 43 ms with 4096, on a desktop. | fixed (`31cf94a`) |
| R12-14 | medium | `LogView.qml` (`follow`) | Who scrolls up to read is taken back to the end by the next record. | fixed (`31cf94a`) |
| R12-15 | medium | `network-backend.cpp`, `log-core.cpp` (`flushNow`) | Records are lost without a word: while the collector is down, at the start with `udp` and a host name, and all above 4096 in one turn of the loop. | fixed (`31cf94a`) |
| R12-16 | medium | `log-core.cpp` (`handler`) | Names with letters outside ASCII are mangled: the category `größe` arrives as `grÃ¶Ã…`, so no filter for it matches. The same for file names. | fixed (`31cf94a`) |
| R12-17 | medium | `qore-fs.cpp` (`list`, `glob`, `walk`) | Devices, pipes, sockets and links to nowhere are left out: `Fs.glob("/dev/ttyUSB*")` is always empty. The docs promise everything. | fixed (`31cf94a`) |
| R12-18 | medium | `qore-fs.cpp` (`copyTree`) | A copy into the directory itself goes on until the path is too long (1011 directories). Links to directories are followed, which the docs deny: two links to `.` made 73,000 files in five seconds. Pipes and links to nowhere are left out and the result is still true. A directory with mode 700 becomes one with 775. | fixed (`31cf94a`) |
| R12-19 | medium | `qore-fs.cpp` (`list`, `glob`, `walk`) | Patterns ignore the case: `*.conf` matches `A.CONF`. | fixed (`31cf94a`) |
| R12-20 | medium | `log-core.cpp` (`inject`), `remote-state-host.js` | The log records of a remote device go to the terminal of the user with their escape sequences. | fixed (`31cf94a`) |
| R12-21 | medium | `log-backend.cpp`, `network-backend.cpp`, `log-singleton.cpp` | Wrong values are taken without a word: a level `"wanr"` in `setFilter()` (then all records pass), an unknown `mode`, `format` or `transport` (then the default), port 70000 (then 4464), `callbackBackend(5)`. | fixed (`31cf94a`) |
| R12-22 | medium | `log-core.cpp` (`addBackend`) | C++ only: called in another thread it blocks forever, and then every thread that logs: the warning of Qt about the thread comes while the mutex is held. | fixed (`31cf94a`) |
| R12-23 | low | `log-logger.cpp` | `inf("value", undefined)` logs `value`, text is cut at a NUL character, and `hexdump()` of something without bytes says `(0 bytes)`. | fixed (`31cf94a`) |
| R12-24 | low | `file-backend.cpp` | A write that fails (disk full) is not reported. The lines have a time but no date. A message with a line break looks like several records; the `line` format of the `NetworkBackend` too. | fixed (`31cf94a`) |
| R12-25 | low | `log-core.cpp` (`flushNow`), `network-backend.cpp` | A backend removed in its own callback still gets the rest of the drain. A `NetworkBackend` that is removed leaks its client list. | fixed (`31cf94a`) |
| R12-26 | low | `docs/qorejs/14-logging.md`, `qore-crypto.h` | Debug records are said to be off by default, they are on. `QT_LOGGING_RULES` wins over `setRules()`, which is not said. Arguments are not joined as `console.*` does it. The bounds of `randomInt()` are not clamped to 32 bit but wrap. | fixed (`31cf94a`) |
| R13-1 | critical | `cli.js` (`resolveTargets`) | An index is looked up in the last print of any node: `/b print`, then `/a remove 0` removes the row of `/a` that has the id of the first row of `/b`. A print from a script or a view counts too. | fixed (`e39aeb2`) |
| R13-2 | critical | `cli.js` (`exportKvs`) | `export` writes values as they are. What follows a line break in one is a line of its own, and `import` runs it: with `js …` JavaScript on the device. The value may come from a web form or from the network. | fixed (`e39aeb2`) |
| R13-3 | high | `CMakeLists.txt` | An installed qorejs has `qorejs/cli` but not `cli-tui.qml`, `cli-view.qml` and `modal-host.js`: `cli.runTui()` and `cli.runView()` always throw there. `qr.js` is not installed either. | fixed (`2801d8a`) |
| R13-4 | high | `cli.js` (`coerceValue`) | Numbers are read up to the first character that does not fit: `mtu=12abc` stores 12, `1e3` stores 1, `0x10` stores 0, `1.9` stores 1. | fixed (`2801d8a`) |
| R13-5 | high | `cli.js` (`parseArgs`) | Words that are not understood are dropped without a message: `add name=My Host` stores `My`, `set a0 mtu 1500` changes nothing and says ok, `find a0` and `print wher name=a0` list everything (and set the indices for the next `remove`). There is no quoting, so `export` followed by `import` cuts every value with a space and reports success; a value `x mtu=9` sets another field. | fixed (`2801d8a`) |
| R13-6 | high | `qr.js` (`render`) | With `inverse` (`QOREJS_QR=inverse`, for a dark terminal) the halves of each cell are exchanged but full and empty are not: about half of all modules are wrong, no reader can take it. The test asserts just that. | fixed (`2801d8a`) |
| R13-7 | high | `cli-view.qml` | The form is not as high as its content and does not scroll: with one enum of 5 values the last field is on the border and the buttons are below the frame, with 14 fields on 24 rows there is no OK button. | fixed (`2801d8a`) |
| R13-8 | medium | `modal-host.js` | A modal that emits `done` in `Component.onCompleted` stays up for ever, the promise is never settled. When the item of a modal is destroyed from elsewhere, closing throws: the prompt never comes back and Ctrl-C does nothing. | fixed (`2801d8a`) |
| R13-9 | medium | `test.js` (`deepEqual`) | Equal for it: `{a: undefined}` and `{b: 1}`, two different dates, `ArrayBuffer`s, `Map`s, regular expressions, `{}` and `[]`. A strict version was tried with all 12 test files that use it: none fails. | fixed (`2801d8a`) |
| R13-10 | medium | `cli.js` (`renderTable`) | Control characters in a value go to the terminal: a name from the network can move the cursor or clear the screen, a line break tears the table apart. | fixed (`2801d8a`) |
| R13-11 | medium | `cli-view.qml` | A field without a value (SQL `NULL`) shows the text `null`, and typing adds to it. | fixed (`2801d8a`) |
| R13-12 | medium | `cli.js` (`execSet`, `execRemove`) | When one of several rows fails, those before it are written already, and the message does not say so. With SQL there is no transaction. | fixed (`2801d8a`) |
| R13-13 | medium | `cli-view.qml` | In an `add` form an enum shows its first value as chosen, but OK says the field is required: that value can only be taken by moving away and back. | fixed (`2801d8a`) |
| R13-14 | medium | `cli.js` | Rows named `constructor` or `toString` cannot be selected, also not by id, and completion leaves such names out: the sets of names seen are plain objects. | fixed (`2801d8a`) |
| R13-15 | medium | `cli.js` (`resolveSelector`) | A range is walked before it is checked: `remove 0-300000` makes 10 MB of error text, a larger one takes all memory. | fixed (`2801d8a`) |
| R13-16 | low | `cli.js` (`matchWhere`) | `where` with a field that does not exist finds nothing instead of an error, and `up=yes` does not match although `set` takes it. | fixed (`2801d8a`) |
| R13-17 | low | `cli-view.qml` | Started at `/` the right side is empty; an unknown start path opens the last node; `e` on a container throws a `TypeError` into the log. | fixed (`2801d8a`) |
| R13-18 | low | `cli.js` (`arrayBackend`) | With `id` in the schema two rows can get the same one, also by the automatic number; the second cannot be reached any more. | fixed (`2801d8a`) |
| R13-19 | low | `cli.js` (`sqlBackend`) | Column names such as `order` or `shell-port` are not quoted: `add` and `set` fail with "Parameter count mismatch". | fixed (`2801d8a`) |
| R13-20 | low | `cli.js` (`qobjectBackend`) | `objectName` declared in the schema of the node, as the comment recommends, stays empty. | fixed (`2801d8a`) |
| R13-21 | low | `cli.js` (`replay`) | A line `js` in a script switches the user to JavaScript mode and takes the rest of the script for JavaScript; a line with a path moves the user there. With errors the summary "imported 1/2" is not shown. | fixed (`2801d8a`) |
| R13-22 | low | `cli.js` (`helpText`) | `print detail` is documented and does nothing; `set ?` at a singleton asks for a selector; the help of a typed verb does not name its parameters; a verb of the node with the name of a built-in one is listed twice and has the help of that. | fixed (`2801d8a`) |
| R13-23 | low | `cli.js` (`parseLine`, `complete`) | `ip/firewall print` is an unknown verb, and Tab offers the children of the root there. | fixed (`2801d8a`) |
| R13-24 | low | `cli.js` (`buildNode`, `normalizeField`) | Not checked when the tree is built: a verb named `import` or `js`, which never runs, or like a child; default values against their type; a type named `constructor`. | fixed (`2801d8a`) |
| R13-25 | low | `cli.js` (`liveBackend`) | A function that returns nothing gives "Cannot read property 'length' of null"; `id` is written into the rows of the caller; `add` says "read-only" also when `set` works. | fixed (`2801d8a`) |
| R13-26 | low | `cli.js` (`subscribe`) | Who unsubscribes while a change is reported makes the next subscriber miss it; the backend stays connected after the last one has gone. | fixed (`2801d8a`) |
| R13-27 | low | `cli.js` (`runTui`, `runView`) | `file://` plus the path as it is: with `#`, `?` or `%` in a folder name the front-end is not found. | fixed (`2801d8a`) |
| R13-28 | low | `cli.js` (`columnWidths`) | Columns are measured in characters, not cells: Chinese or Japanese names and emoji shift the rest of the row. | fixed (`2801d8a`) |
| R13-29 | low | `cli-tui.qml`, `repl-tui.qml` | Ctrl-C with a half typed line ends the session, as plan 018 has it. Shells and the REPL of Node only drop the line; the typed text is lost by habit. A question of taste, not a fault. | fixed (`2801d8a`) |
| R13-30 | low | docs | `docs/wui/cli-web.md` says `cli.js` is not installed. There is no user documentation for `qorejs/cli`, `qorejs/test` and `qr.js`. Comments name a file `cli-form.qml` that does not exist and call the web view missing. | fixed (`2801d8a`) |
| R13-31 | medium | `tui-screen-base.cpp`, `repl-tui.qml`, `cli-tui.qml` | Found while fixing R13-29: at a real terminal the screen ends the process on every Ctrl-C, whatever the handler does. Ctrl-C in a modal ended the whole session, although the documentation says it only ends the modal. The tests used a headless terminal, where this does not happen. | fixed (`2801d8a`) |
| R14-1 | high | `js-serial-port.h` (`waitForReadyRead`) | Always returns `false`, at once: it calls the empty version of the base class. Every serial script that reads without the event loop gets nothing. No test called it. | fixed (`9dd810a`) |
| R14-2 | high | `js-udp-socket.h` (`bind`) | `bind("127.0.0.1", 5000)`, as in Qt and as in `QTcpServer.listen()`, takes the address for the port: it listens on a random port of all interfaces and returns `true`. `bindAddress()` does it right but is not documented. | fixed (`9dd810a`) |
| R14-3 | high | `buildroot/package/qorejs` | Cannot be built with Buildroot 2026.11: it needs `qt6httpserver` (on by default), `qt6connectivity` and Yoga, and Buildroot has none of them. Selecting an unknown package is not reported; without Yoga CMake stops. Not documented. There is no `external.desc` either, although the recipe expects an external tree. | fixed (`9dd810a`) |
| R14-4 | medium | `qorejs.mk` | With `BR2_PACKAGE_QOREJS_NETWORK` off CMake still asks for Qt Network, since nothing turns `QOREJS_BUILD_LOGNET` off. | fixed (`9dd810a`) |
| R14-5 | medium | `qorejs.hash` | The checksum of `LICENSE` is from before the project was renamed: `make qorejs-legal-info` stops with "wrong sha256 hash". Seen with Buildroot 2026.11. | fixed (`9dd810a`) |
| R14-6 | medium | `js-date-time.h` (`secsTo`) | Takes seconds since 1970, not a `QDateTime` as in Qt. With a `QDateTime` it returns the distance to 1970, without an error. | fixed (`9dd810a`) |
| R14-7 | medium | `tests/run-tests.sh` | `// requires:` is read only in JS and QML tests. In a build without plugins 62 of 390 tests fail, nearly all of them shell tests that need a plugin. | fixed (`9dd810a`) |
| R14-8 | medium | `tests/run-tests.sh` | No time limit per test. One that hangs stops the suite, in CI until the job is ended after 60 minutes; a comment in `release.yml` says so. | fixed (`9dd810a`) |
| R14-9 | medium | `tests/run-tests.sh`, `ci-test.sh` | Skipped tests are not counted: the end is "All tests passed" however many there were. 175 places can skip. In CI `test-tui-logview.sh` always does, because `python3-pyte` is not installed. | fixed (`9dd810a`) |
| R14-10 | medium | `tests/tui/*.sh` | R0-2 in general: about 60 tests look only at the output, not at the exit code, so a crash after the last line passes. Measured over the whole suite: at present none hides one. | fixed (`9dd810a`) |
| R14-11 | medium | `lib/log/tests`, `release.yml` | The QtTest suites of QoreLog run in no script and not in CI, only by hand. A build without plugins is not built anywhere either. | fixed (`9dd810a`) |
| R14-12 | medium | `examples/find.js` | Follows links to folders: with a link to a parent folder it does not end. | fixed (`9dd810a`) |
| R14-13 | medium | `tests/test-examples.js` | 66 of the examples are named in no test, 33 of them in `examples/tui`. Started by hand, every QML one runs without an error. | fixed (`9dd810a`) |
| R14-14 | low | `qoreml-main.cpp` | Installed anywhere but in `/usr`, `qoreml` does not find `Tui` and the other modules beside it, `qorejs` does. | fixed (`9dd810a`) |
| R14-15 | low | `js-command-line-option.h` | The constructors of Qt with only a name or a list of names are missing. | fixed (`9dd810a`) |
| R14-16 | low | `test-examples.js`, `test-telnet-repl*.js`, `test-v4-quirks.js` | Run `../build/qorejs` whatever `QOREJS_BIN` says. With another build they test the wrong one; CI makes a link for them. | fixed (`9dd810a`) |
| R14-17 | low | `test-cli.sh` and others | Fixed file names in `/tmp`: they fail when another user has run them, and two runs at once get in each other's way. | fixed (`9dd810a`) |
| R14-18 | low | 145 QML files | Imports with a version, against the rule: 39 in `examples`, the others in `tests`. `examples/clock.qml` ends with `exit()` instead of `Qt.exit()`. | fixed (`9dd810a`) |
| R14-19 | low | docs | Not documented: `QOREJS_SERVE_DOCS`, `--ble-phy`, `QOREJS_BLE_PHY`, `QOREJS_BLE_PHY_ALLOW`, `addImportPath()`, `importPaths()`. Two dead anchors (`#exit-two-kinds`), two references to a list of quirks that `CLAUDE.md` no longer has. `examples/README.md` leaves out 23 examples. | fixed (`9dd810a`) |
| R14-20 | low | `tests/run-tests.sh` | One test after the other. With 8 at a time the suite takes about a minute and has been stable in this review. | fixed (`9dd810a`) |
| R14-21 | low | tests | Coverage: 88% of the lines of `lib` and `app`. Never called, among others: most of `QSqlDatabase` and `QSerialPort`, `QHttpServer` routes with more than one argument, `QHostInfo.reverse()`, the sync functions of the sockets, insert and delete of lines in the terminal emulator, colour setters of the widgets. Called by hand now: right, except R14-1, R14-2 and R14-6. Four files in `tests` are used by nothing. | fixed (`9dd810a`) |
| R15-1 | high | `js-http-server.cpp` | Nothing closes an HTTP connection that sends no request. About 250 of them (limit 256 files), or 1050 (limit 1024), make a serve host unreachable without any login, and it then uses a whole CPU core: the port stays readable while `accept()` fails. It recovers when they leave. | fixed (`6acf915`) |
| R15-2 | medium | `js-tcp-server.cpp`, `log/net/network-backend.cpp` | The same full CPU core in a `QTcpServer` that has no file left (measured). The listener of the network log uses the same Qt class without a guard (measured after the review: 2.0 s CPU in 2 s with 32 files). | fixed (`6acf915`) |
| R15-3 | medium | `cli.js` (`cellWidth`) | An own, shorter table of character widths than `tui::charWidth()`: 76504 code points differ. `✅ ok` counts 4 cells and takes 5, so the columns after it are shifted. | fixed (`6acf915`) |
| R15-4 | medium | `cli.js` (`runVerb`) | A verb that returns a promise prints `[object Promise]` with `ok: true`; its failure is not seen. | fixed (`6acf915`) |
| R15-5 | medium | `worker.cpp` | The host cannot learn that its worker failed: the error only goes to stderr, `onerror` is never called. | fixed (`6acf915`) |
| R15-6 | medium | `worker.cpp` | `Sys`, `Fs`, `Crypto`, `Bytes` and `Log` are undefined in a worker. Not documented. | fixed (`6acf915`) |
| R15-7 | low | `ScrollView` | The scroll bar covers the last column of the content: `123456789X` shows no `X`. | fixed (`6acf915`) |
| R15-8 | low | `TuiPopup` | `closeOnClickOutside` has no effect with `modal: false`, and the table in the docs does not say so. | fixed (`6acf915`) |
| R15-9 | low | `js-web-socket.cpp` | `send()` on an accepted `WebSocket` after it closed throws `Property 'send' of object TypeError: Type error is not a function`; one opened by the script returns 0 and warns. | fixed (`6acf915`) |
| R15-10 | low | `lib/tui-qml` | `_paintStyled` is there twice, 31 lines (`Label.qml`, `List.qml`). | fixed (`6acf915`) |
| R15-11 | low | `js-ssl-socket.h`, docs | `connectToHost()` lacks the form with an open mode that `QTcpSocket` has. The differences of (c) are not documented in one place. | fixed (`6acf915`) |
| R15-12 | medium | `lib/qt-bindings/dbus` | A value inside a `v` cannot be given a type (notification hints cannot be sent), a call has no timeout, a script cannot see the sender. Missing features: a plan of their own. | fixed (`plans/done/031-dbus-typed-values.md`) |

## Status record

### Slice 0 — baseline (2026-12-25)

- Suite, 316 tests, 8 at a time: 1 failure (R0-3) in the first run, 0 in two
  repeats. 3 skips: one needs the Python module `pyte`, two need
  `QOREJS_WEB_SMOKE=1`. **The browser smoke tests were therefore not run.**
- ASan + UBSan build (`-O1 -Wall -Wextra`): no compiler warnings, no sanitizer
  reports over the suite. Two tests failed: R0-3, and `test-tui-palette.sh`, which
  clears the environment and so reads the leak report as output (not a bug).
  Leak checking was off, because the engine is leaked by design. No TSan run.
- clang static analyzer, 160 files: 4 reports. The two in `js-bluez-object.cpp`
  are false positives (watchers are parented); two point into Qt headers.
- Qt lint scripts and `qmllint`: mostly style. The `QString::arg()` hits are false
  positives. `clang-tidy` and `clazy` are not installed.
- R0-1 rates, 1500 runs each, 24 parallel: WebSocket client check 33 crashes;
  `x.send(); exit(0)` 14; exit after the reply finished 0; `QNetworkAccessManager`
  exiting after `finished` 0; no networking 0. An identical crash was recorded on
  2026-12-14. `TuiInlineRegion` documents relying on the engine being leaked, so
  the fix has to account for that.
- R0-3 rates: failed in the first normal and the first sanitizer suite run; passed
  in both later suite runs and in about 730 runs outside the suite.

### Slice 1 — remote/serve hosts, authz, TLS, device seam (2026-12-25)

- Read in full at `1784403`: everything in the slice, including the wasm glue and
  the REPL front-ends. No review agents used.
- 25 findings: 1 critical, 4 high, 10 medium, 10 low. Unless the row says "code
  trace", each was reproduced against the built binary on loopback.
- R1-1 and R1-2 fixed at once, each with a regression test. The new
  `test-qorejs-ca.sh` fails on the old tool.
- R1-3, R1-4 and R1-5 fixed next (`test-rung5-evil.sh`, `test-rung5-write.sh`,
  `test-mdns-restart.sh` §7); the first two were seen failing on the unfixed build.
- The other 18 in one batch: `test-rung5-robust.sh`, `test-serve-startup.sh`,
  `test-remote-shared.js`, `test-device-local.js`, and new cases in
  `test-repl.sh`, `test-serve-authz.sh`, `test-remote-tls.sh` and
  `test-wui-rung1.sh` §14. All seen failing on the unfixed code. Two behaviour
  changes: `_authorize` is now asked about members no `_acl` rule names, and
  `--serve tcp://` refuses to start with `QOREJS_REMOTE_TOKEN` set. R1-14 moves
  to slice 3, R1-15 to slice 2.
- After the fixes the wasm page was rebuilt; `test-wasm-offline-start.sh` and
  `test-wasm-ble.sh` (headless Chrome, simulated Web Bluetooth) pass. Not run: a
  real phone and a real BLE link.
- Pattern to look for in later slices: code after a deferred `exit()` (R1-1,
  R1-16), and tests that check only an exit code or only output (R0-2, R1-1).

### Slice 2 — core and runtime (2026-12-25)

- Read in full at `53c0f22`, and a second time by two `qt-cpp-review` agents (2,000
  lines each). 26 findings: 1 critical, 4 high, 9 medium, 12 low. Unless the row
  says "code trace", each was reproduced. One agent finding did not reproduce as
  described and became part of R2-5.
- Fixed at once: R2-1 with R2-2 and R2-3 (the Worker was rewritten around its
  thread), and R0-1 with R2-4 (the engine is deleted before the application).
  `test-worker-thread.js`, `test-worker-lifecycle.sh` and `test-exit-teardown.sh`
  fail on the old code.
- Crash rates, old and new: `XMLHttpRequest` in flight at exit 41 of 1500, then 0
  of 1500; exit with three workers running 0 of 1000. Deleting the engine without
  stopping its workers first crashed 27 of 600.
- Behaviour changes: `Component.onDestruction` now runs at exit, as under
  `qoreml`; `postMessage(undefined)` in a worker throws, as in the host. A child
  process still running at exit is left alone on purpose.
- The wasm page was rebuilt and its two smoke tests pass; a `Worker` there should only
  print that Qt has no threads (not run).
- For slice 15: `exit()` in a worker ends the whole process; a host cannot learn
  that its worker failed (no `onerror`); a worker has no `Sys`, `Fs`, `Crypto` or
  `Log` global.
- R2-5 to R2-26 and the rest of R1-15 fixed as one batch. New tests:
  `test-script-errors.sh`, `test-session-seam.js`, `test-signal-handler-fds.sh`,
  `tui/test-host-leftovers.sh`, `embed-check.cpp` (run by `test-shared-tracker.sh`),
  and two sections in `test-repl.sh`. All but `embed-check` were run against the old
  build and fail there; R2-18 was reproduced there with a separate probe.
- Found on the way: `Session` had a `destroy()` of its own that JavaScript never
  reached, since QML gives every object one. It is removed with its unused
  `ended` signal; the destructor does the work.
- Checks: full suite 329 tests, 0 failed, 3 skipped; both wasm smoke tests; no
  AddressSanitizer or UBSAN report in the core, session, worker, exit and REPL
  tests; 0 of 1000 failed exits with a session, timer, promise and signal
  handler alive.
- Behaviour changes: a script or module that throws a non-`Error` exits 1, a script
  that ends in an `Error` value exits 0; `signalToPromise` with an unknown signal
  rejects; `require`/`importModule` in a session's document start at the document;
  `QML_IMPORT_PATH` is searched first entry first; a host object made with `new`
  and lent to a session is no longer garbage-collected.
- Not fixed: `importModule()` of a `.js` that a QML document imported still crashes
  (quirk #39); nothing tells the loader about it.

Carried over to later slices:

- Slice 3: R1-14; the rest became R3-2, R3-6 and R3-7.
- Slice 6: `js-dbus-object.cpp` judges by `isError()` alone; the D-Bus classes keep
  one engine pointer per thread, as in R3-2. Became R6-1 and R6-3.
- Slice 7: `GattServer` stores the value of a `prepare-authorize` request, as in R6-16.
  Became R7-11.
- Slice 8: `JsProcess` is not pinned while it runs. A typed array given to a `QByteArray`
  parameter arrives empty: `QFile.write(new Uint8Array([1, 2]))` writes nothing and returns
  0, `QCryptographicHash.addData()` hashes nothing (found with R7-5). Became R8-9, R8-3 and R8-7.
- Slice 12: `lib/log/qml/log-callback-backend.cpp`, the same. So does
  `app/qorejs/tui-host.cpp`; take it with the TUI slices.

### Slice 3 — network and HTTP server (2026-12-25)

- Read in full at `67f9737`, without agents. 22 findings: 1 critical, 4 high, 9
  medium, 8 low. All reproduced except the comments in R3-22.
- R3-1 came from slice 2 and was missed because its memory check ran only the
  core tests and no test exited with a request in flight. Fixed at once;
  `test-exit-live-objects.sh` fails on `8ec9732`. The whole suite now runs under
  AddressSanitizer: 330 tests, 0 failed, 0 reports. The native suite passes as
  well, and both wasm smoke tests.
- Checked and fine: header values with line breaks are refused by Qt; traversal
  outside a static root is refused; a host name given to `listen()` fails instead
  of binding every address.
- R3-2 to R3-22 and R1-14 fixed as one batch. `js-http-server.cpp` was taken apart:
  `HttpConnection` (one per accepted socket, for what Qt 6.8 does not tell),
  `HttpAnswer` (every response is written there), `StaticMount` and `JsWebSocket`.
  Port, engine and byte helpers for all bindings are in `lib/qore-core/js-args.h`.
- Peak memory of the attacks and leaks in the table, old and new: host with a peer that
  does not read 372 to 665 MB, now 40 to 67 MB; 400 replies of 1 MB on one manager
  441 MB, now 100 to 162 MB; a 200 MB body, message or header block at most 104 MB
  plain and 157 MB over TLS; three slow downloads of a 150 MB file 35 MB.
- New tests: `test-http-contract.sh`, `test-http-engines.sh`, `test-http-limits.sh`,
  `test-network-args.js`, `test-network-lifecycle.sh`, `test-websocket-client.js`,
  `test-tls-chain.sh`, `tui/test-serve-slow-peer.sh`, and seven cases in
  `test-httpserver-wsauth.js`. All fail on the old build. The stalled-close and
  slow-telnet paths have no old counterpart; the latter was checked by hand only,
  because of R9-1.
- Checks: full suite 338 tests, 0 failed, 3 skipped; under AddressSanitizer and UBSAN
  0 reports, where only the memory bounds of `test-http-limits.sh` and
  `test-serve-slow-peer.sh` are exceeded; the wasm page rebuilt, both smoke tests pass.
- Behaviour changes: request bodies and WebSocket messages over 32 MiB are refused
  (413, 1009), in the serve hosts over 64 KiB and 4 MiB; a host drops a peer with more
  than 8 MiB unread (`QOREJS_MAX_MESSAGE`, `QOREJS_MAX_BACKLOG`); a port out of range
  throws; a file outside a static root is 404 instead of 403, and other methods than
  GET and HEAD are 405; an array returned by a handler is JSON; an upgrade hook that
  returns a Promise or throws anything refuses; an accepted TCP connection holds the
  event loop; a finished reply belongs to the script, not to its manager.
- To decide: an upgrade hook that returns `undefined` still accepts, as documented. A
  forgotten `return` therefore opens the gate. Decided 2026-12-26: only `true` accepts.
- For slice 15: an accepted `JsWebSocket` deletes itself on disconnect, so a late
  `send()` throws a TypeError; a TUI could skip frames for a slow peer instead of
  queueing them; Qt 6.8 never closes an idle HTTP connection.

### Slice 4 — WUI C++ (2026-12-25)

- Read in full at `017fb76`, without agents. 21 findings: 4 high, 10 medium, 7 low.
  All reproduced except R4-21.
- The tree sync was checked with random changes against a fresh dump (rows inserted,
  removed, sorted and edited, routes, viewers coming and going), under
  AddressSanitizer: 12,000 steps on a shared page without a difference; with
  `perViewer` 9,000 steps, where R4-8 is the only cause of one.
- Checked and fine: title and stylesheet names are escaped in the served page; server
  and browser agree on `attrs` and `href`, both take them from the document as they
  are; a row that removes itself in its own handler.
- R4-1 to R4-23 fixed as one batch, R4-22 at once when it turned up. New frame
  `listen` (`docs/wui/spec.md` §2.2). `sanitizeInline` is a scanner now instead of a
  regular expression.
- Old and new: 1600 rows with 5 viewers under `perViewer` 4.2 s, now 0.12 s; 192 KB of
  unfinished tags 3.0 s, now 0.02 s.
- New test: `tests/test-wui-sync.qml`, one case per finding against made-up browsers in
  one process; 20 of its 21 cases fail on the old build, three of them by a crash. The
  other (`huge-numbers`, R4-21) is undefined behaviour without a visible effect.
  `test-wui-rung1.sh` has the browser's half of `listen`, and its late click on a removed
  row must no longer count.
- Checks: full suite 339 tests, 0 failed, 3 skipped; under AddressSanitizer and UBSAN 0
  reports, with only the two memory bounds of slice 3 exceeded; the tree sync again with
  random changes, 45,000 steps in three routing variants, now with `navigate()` to the same
  path, redirects and changing tags: no difference; the scanner against the old
  expression on 7.3 million random texts: no difference; R4-22 in shuffled orders of the
  test 1 crash in 48 runs before, 0 in 240 after (in the fixed order every run before);
  WUI in a real Chrome, the wasm page rebuilt and its two smoke tests pass.
- R4-22 has no minimal reproduction: the trace shows the name freed between marking and
  sweeping, and the Qt sources have no write barrier there, in `dev` either. Not
  reported to Qt yet. The `Tui` half is fixed by analogy, its crash was never seen.
- Behaviour changes: a write to a `readOnly` field or a control of a disabled
  `Fieldset`, or of a value a `Select` does not offer or that exceeds `maxLength`, is
  dropped and answered with the device's value; a frame for a node that was there before is
  dropped without counting; `router.back()` under `perViewer` moves only the viewer who
  clicked; paths are percent-encoded in the address bar; a route rendered on the server
  stays up to 10 s for its browser; a capability call is rejected when its element goes.
- For slice 15: `perViewer` changed at runtime does not bring the views in line; nested
  routes could be per viewer. For slice 5: `sanitize()` in `lib/web/wui.js` is quadratic
  like R4-13 was.

### Slice 5 — browser side (2026-12-25)

- Read in full at `9f70ea8`, without agents. 23 findings: 3 high, 9 medium, 11 low. All
  reproduced in a real Chrome, in node or in qorejs, except the two marked as a code
  trace. R5-1, R5-2, R5-5 and R5-8 with a real `--serve-web` host.
- The patcher was checked against a fresh build of the same tree: 1500 random trees, each
  with live changes and a resume. R5-13 is the only cause of a difference (29 trees, 0 with
  it corrected in a copy).
- Checked and fine: the sanitizer lets no script, handler or `javascript:` link through;
  `CliView` creates no write control under `readOnly`, and an id-less row cannot be
  removed; focus and caret survive a resume.
- R5-1 to R5-23 fixed as one batch. The patcher now keeps the user's own input apart from
  the server's values (`node.own`), instead of looking for it in the DOM.
- New tests: `tests/test-wui-client.js` (25 cases without a server, on a fake DOM that is
  now a file of its own, `tests/tui/fake-dom.js`; 24 fail on the old code),
  `tests/test-cli-web.qml`, `tests/tui/test-rung5-silent.sh` (a frozen device), and cases
  in `test-wui-sync.qml`, `test-cli.js`, `test-wui-rung0.sh` and `test-wui-rung1.sh`, the
  last two in a real Chrome.
- Checks: full suite 342 tests, 0 failed, 3 skipped; the WUI, CLI and state tests under AddressSanitizer
  without a report; the tree fuzz again, 1500 trees: no difference; the new scanner
  against the old expression on 4.1 million random texts: no difference; a hidden tab in
  Chrome runs its hooks; a device cut off the network: veil after 14 s, before 450 s; the
  wasm page rebuilt and its two smoke tests pass.
- Behaviour changes: a `Select` whose value matches no option shows blank; controls inside
  a clickable element work, and the element still gets its click; clients ask a quiet
  device for a sign of life and give it up after 15 s (`Device.Remote.idleInterval`, 0 =
  never), also when a handler blocks it that long; `logout()` rejects when the device did
  not confirm it.
- Not done (code trace only): a write of another viewer that crosses one's own on the way can leave a
  different value on the screen than on the device, as before.

### Slice 6 — D-Bus and BlueZ scripts (2026-12-25)

- Read in full at `4dda733`, without agents. 23 findings: 2 critical, 3 high, 9 medium, 9
  low. All reproduced on a private bus, the BlueZ ones against a stand-in `org.bluez`,
  except the part of R6-23 marked as a code trace.
- R6-1 and R6-2 fixed at once. `tests/test-dbus-crash.sh` fails in all four parts on the
  old plugin. Full suite 343 tests, 0 failed, 3 skipped; the D-Bus and BlueZ tests under
  AddressSanitizer without a report.
- Behaviour change with R6-2: `call(method, [null])` throws a `TypeError` instead of
  returning `undefined` with `lastError()`, and so does an invalid method name; an
  interface made with an invalid service, path or interface name is not `isValid()`.
- R6-3 to R6-23 fixed as one batch. The three `lib/bluez-*.js` share `lib/bluez-common.js`
  now. An answer goes out through one function, which sends an error when Qt cannot send
  the reply. `QDBusInterface` got `unsubscribe()` and `lastErrorName()`, the `callAsync`
  callback the error's name; the mDNS announcement uses the first to drop what it heard
  of an Avahi that is gone.
- New tests: `tests/test-dbus-binding.sh` (7 parts) and `tests/test-bluez-scripts.sh`
  (6 parts, against `tests/helpers/fake-bluez.py`, which learned to delay and to refuse).
  Every part fails on the old code. Memory: 10,000 exports and 10,000 subscriptions taken
  back grow the process by less than 2 MB, against 73 MB for the exports alone.
- Checks: full suite 345 tests, 0 failed, 3 skipped; the D-Bus, BlueZ, mDNS and teardown
  tests under AddressSanitizer without a report. Not checked with a real bluetoothd or a phone.
- Behaviour changes: a pairing handler accepts with `true` only; a call or a property
  write of other types than declared is answered `InvalidArgs` (among the number types a
  property takes any that fits, because a script cannot choose the one inside a `v`);
  subscriptions stay until they are ended, without keeping the process; a bus name other
  than `session` and `system` is not connected; a refused advertisement gives up its
  export, a retry needs a new object; `register()` and `unregister()` wait for the one
  before; services, characteristics and descriptors cannot be added once `register()` was
  called.
- Checked and fine: replies nested to the limit of the bus decode; `ay` and `as` in
  containers; a delayed reply given after its object and its connection are gone.
- For slice 15: `lib/bluez-*.js` and the `Qore.Bluetooth` elements do the same twice, and
  only the elements survive a bluetoothd restart; a value inside a `v` cannot be given a
  type (a number is always `d`, a list is refused, so notification hints cannot be sent);
  no timeout for a call; a script cannot see who called it or sent a signal.

### Slice 7 — Bluetooth and J-Link (2026-12-25)

- Read in full at `13abd8a`, without agents. 25 findings: 2 critical, 5 high, 12 medium, 6
  low. All reproduced except the parts marked as code traces: the central against a
  stand-in BlueZ with one device, the server elements against `tests/helpers/fake-bluez.py`,
  J-Link against a stand-in library, `LePhy` against a socket pair. No radio, no probe.
- R7-1 to R7-3 fixed at once. `tests/test-bluetooth-crash.sh` fails in all three parts on
  the old plugins. Full suite 346 tests, 0 failed, 3 skipped; the Bluetooth and J-Link tests under
  AddressSanitizer without a report.
- R7-4 to R7-25 fixed as one batch. Handles are compared as Qt compares them and end with
  their scan or link; a registration remembers the adapter and bus it was made with.
- New tests: `tests/test-bluetooth-binding.sh` (12 parts; the central against the new
  `tests/helpers/fake-ble-peer.py`), `tests/test-jlink-binding.sh` (7 parts), two cases in
  `tests/test-ble-frames.js`. Every part fails on the old code, except the second frame
  case, which guards the new buffer. The unregister race of R7-24 stays a code trace.
- Checks: full suite 348 tests, 3 skipped, 1 failed: `test-http-limits.sh`, which fails now
  and then with the plugins from before this slice too (R3-23). The Bluetooth and J-Link tests
  under AddressSanitizer without a report; `tests/tui/test-wasm-ble.sh` in the browser.
  **Not checked with a radio, a phone or a probe.**
- Behaviour changes: a pairing is accepted by `resolve(true)` or an empty `resolve()` only,
  a passkey must be a number; a read or write handler that throws refuses the request; a value
  that is neither bytes nor text, and an adapter address that is none, throw a `TypeError`; a
  J-Link `open()` fails for an absent serial number, an unknown interface or speed, and another
  library than the one loaded; a reconnect needs a new service object, a scan makes new device
  handles; a changed `adapter`, `bus`, `capability` or `defaultAgent` registers anew.
- Smaller ones: J-Link `write()` takes everything or nothing and sends the rest later; one
  warning for a channel that cannot be read; the TCP `error` comes up to 250 ms after the first
  channel closed; `connections` has the devices connected before; `LePhy.request()` refuses an
  unknown coding, `updated` has the address in upper case.
- V4 drops a trailing `undefined`, so `resolve(undefined)` accepts a pairing like `resolve()`
  (quirk #43, documented). To close that, an empty `resolve()` would have to refuse too. It does
  since 2026-12-26, after slice 15.
- Qt's BlueZ backend reads and writes by UUID: of two characteristics with one UUID it always
  takes the first, whichever handle is given. Not ours to fix.
- For slice 15: `phyOf` in `ble-seam.js` keeps an entry for every address ever seen.

### Slice 8 — core bindings, SQL, serial (2026-12-25)

- Read in full at `b3e29c6`, without agents. 25 findings: 3 critical, 7 high, 9 medium, 6
  low. All reproduced, the serial port with a pseudo terminal, no real device.
- R8-1 to R8-3 fixed at once (`a0e666b`). `tests/test-core-crash.sh`: six of its seven parts fail on the
  old build, the seventh guards the new code. Full suite
  349 tests, 0 failed, 3 skipped; the tests of files, streams, hashes, SQL and serial under
  AddressSanitizer without a report.
- Behaviour changes with them: hash and key take bytes or text, anything else throws a
  `TypeError`; `QMessageAuthenticationCode.result()` throws without a key; `read(n)` returns
  at most 16 MB at a time from a device that does not say how much it has.
- Checked and fine: unmatched `endGroup()` / `endArray()` and XML end tags; `(a+)+$`
  on a text it cannot match takes 26 ms; a database closed with a live query; an
  `entryList()` filter given as a string; an unknown location for `QStandardPaths`.
- R8-4 to R8-26 fixed as one batch. Bytes from and to a script go through the header-only
  `lib/qore-core/js-bytes.h`, which `lib/qore-qml` uses too (so `Bytes` and `Mime` need nothing
  in slice 12).
- New tests: `tests/test-core-binding.sh` (24 parts), `tests/test-sql-binding.sh` (6 parts),
  `tests/test-serial-hangup.sh`, #44 in `tests/test-v4-quirks.js`. All parts fail on the old
  build but three: `watched-again` and `process-in-session` guard the new code, `parser-repl`
  the old behaviour of the prompt.
- Checks: full suite 352 tests, 0 failed, 3 skipped (`test-http-limits.sh` failed once in an
  earlier run, R3-23); 48 tests of the core, SQL, serial, HTTP, D-Bus, session and worker
  bindings under AddressSanitizer and UBSAN without a report; the wasm build. **The lost serial
  device is checked with a pseudo terminal only, not with a USB adapter.**
- Behaviour changes: what is neither bytes nor text throws a `TypeError` in `write()`, `post()`
  and the like; so does binding an array, an object or a function, or a placeholder the statement
  does not have (`name` works like `:name`), and an unknown hash algorithm; a timer interval
  outside 0..2147483647 ms throws a `RangeError`; a lost serial device reports `ResourceError` and
  closes the port; `new QSettings("Org", "App")` is Qt's; `process()` and `showHelp()` end the
  script from a callback too, and `process()` without arguments takes `argv`;
  `QDataStream.readBytes()` gives what is there; XML attributes keep their prefix;
  `startDetached()` uses the directory and files that were set, a `null` environment value
  leaves the variable out.
- Smaller ones: `exec()` with an array bound for `execBatch()` throws; a function as a setting
  throws; a second database of the same name closes the first; `QUrl.url()` and
  `toDisplayString()` take formatting options, `toString()` cannot (V4 drops the argument).
- For slice 14: `tests/test-v4-quirks.js` starts `../build/qorejs` whatever `QOREJS_BIN` says.

### Slice 9 — TUI terminal layer (2026-12-26)

- Read in full at `b9cf41c`, without agents. 24 findings: 2 critical, 6 high, 11 medium, 5
  low, and one for slice 11. Reproduced against the served host, in a pseudo terminal, in tmux
  and with the buffer terminal, except these code traces: `nohup` in R9-8, and of R9-23 and
  R9-24 all but the CR LF.
- R9-2 and R9-3 fixed at once. A size is at most 1000 x 500, from whatever terminal; a control
  character in a cell is drawn as `?`. `tests/tui/test-serve-size.sh` and
  `tests/tui/test-tui-cell-control.js` fail on the old build.
- Checks: full suite 354 tests, 3 skipped, 1 failed: `test-http-limits.sh` (R3-23), three
  re-runs of it passed. 47 tests of the terminal, the keys, the mouse and the served screen under
  AddressSanitizer and UBSAN without a report; `test-serve-slow-peer.sh` is 1 MB over its memory
  limit there (171 of 170), which is the sanitizer.
- R9-1 and R9-4 to R9-24 fixed as one batch. R9-22 was logged as low; that `€` cannot be
  typed was only seen with the fix, so it is high.
- One more found on the way and fixed with R9-18: a telnet client whose user typed within the
  first second was taken for a qorejs client, and the host hung up.
- New shared pieces: `render/utf8-decoder.h`, `render/ansi-palette.h`, `terminal/fd-write.h`,
  `widgets/text-cursor.h`, and an own table for the width of characters.
- New tests: `test-tui-key-parser.js`, `test-tui-vt-emulation.js`, `test-tui-render-cells.js`,
  `test-tui-tty.sh`, `test-serve-protocol.sh`, and a slow client in `test-serve-ws.sh`, all in
  `tests/tui/`. Each fails on the old build. The telnet fixtures sent the wrong form the host
  expected; they send the right one now.
- Checks: full suite 359 tests, 0 failed, 3 skipped; 161 tests of the terminal, the keys, the
  mouse and the served screen under AddressSanitizer and UBSAN without a report (only
  `test-serve-slow-peer.sh` is over its memory limit there, 173 to 230 of 170 MB; without the
  sanitizer it takes 39 to 65); `busybox telnet`, an inline region and typing in
  tmux. **Not checked on a real Linux console, rxvt, PuTTY or a Buildroot target**: their keys
  come from their documentation, the missing locale from an empty `/usr/lib/locale`.
- Behaviour changes: a script's own signal handler stays in charge while a screen is open, so
  `SIGTERM` does not end that process by itself; with 16 colors a dark gray is visible and normal
  colors are not shown as bright ones; the numbers of the special keys are Qt's (`Key.Up` ==
  `Qt.Key_Up`), the names stay; the wheel sideways and further mouse buttons are no events; the
  `Terminal` widget scrolls when it gets lower, erases in the current background color and gives
  wide characters two cells; a telnet client gets 256 colors if it has them.
- Smaller ones: `Alt+Backspace` deletes a word in `Input`; `Ctrl+Space` arrives as `Key.Null` with
  `Ctrl`; `Backspace`, `Delete` and the arrows take an emoji as one character; at the end of stdin
  the screen goes on without a keyboard.
- For slice 15: `Shift` of a sign is guessed from a US keyboard (`#` counts as shifted). Not in
  the emulator: line-drawing characters (`ESC ( 0`), answers to queries, application cursor keys.
- Left as it is: `InlineRegion.log()` passes escape sequences on, so that a message can have
  colors. Who logs text of a stranger has to clean it.

### Slice 10 — TUI item and screen core (2026-12-26)

- Read in full at `828563d`, without agents. 23 findings: 4 critical, 7 high, 9 medium, 3 low,
  and one for slice 11. All reproduced with the buffer terminal, in a pseudo terminal or against
  the served host.
- R10-1 to R10-4 and R10-23 fixed at once, with R10-5. An item knows whose list it
  is in (`m_parentItem`), and one function takes it out. A `Repeater` takes its delegates off the
  screen and stops their bindings at once and deletes them later, as QtQuick does. What a script
  made is held while it is in use (`js-hold.h`). `tests/tui/test-tui-tree.js` crashes the old
  build.
- Checks: full suite 360 tests, 0 failed, 3 skipped; 159 terminal tests under AddressSanitizer and
  UBSAN without a report. `test-serve-slow-peer.sh` is over its memory limit there, as before, and
  a memory check of `test-serve-protocol.sh` failed once there beside the full suite (17 MB
  more); alone it passed four times.
- R10-6 to R10-22 fixed as one batch. Found with the test for R10-18, and fixed with it: a
  served document never got the mouse at all. A client whose host is killed now switches the
  mouse reports in its own terminal off.
- How it works now: the whole layout style of an item is worked out before every layout; the size
  signals come when all items have their place, and what they change is laid out again before the
  frame is drawn (ten rounds at most, then a warning); who has the focus is checked before every
  frame and key. The rules are in `lib/tui/CLAUDE.md`.
- New tests: `test-tui-focus-scope.js`, `test-tui-mouse-map.js`, `test-tui-layout-props.js`,
  `test-tui-look.js`, `test-tui-inline-size.js` (with `tui-cases.js`) and `test-serve-mouse.sh`, all
  in `tests/tui/`. Each fails on the old build.
- Checks: full suite 366 tests, 0 failed, 3 skipped; 164 terminal tests under AddressSanitizer and
  UBSAN without a report (`test-serve-slow-peer.sh` left out: its memory limit does not hold
  there). All 58 examples in `examples/tui/` drawn at two sizes with the old and the new build and
  compared. A frame with 4500 items takes 2.4 ms, 2.2 before. **Not checked by hand in a real
  terminal.**
- Behaviour changes: a modal `Popup` keeps all keys, clicks and the focus to itself, only
  `keyPressed` of the `Screen` still sees every key; one without anything to focus, not modal, leaves
  the keyboard to the background; what is hidden gets no keys, and the nearest item gets the focus;
  `forceActiveFocus()` is new; `Repeater` and `Popup` are no pages of a `Stack`; the wheel goes to
  the `ScrollView` if nothing in it has an `onWheel`; `ev.x`/`ev.y` in a `ScrollView` count in its
  content; `padding` comes on top of a `border` (the examples that had both for the ring lost their
  `padding`); `Tui.*` values can be taken back, and fill across the parent also with a `width`;
  `width`, `height`, `x`, `y` signal; an `InlineRegion` follows the window and `regionHeight`.
- Smaller ones: a click beside the items of a container that has the focus leaves it there;
  `flexDirection` of a `Button` with children is honoured; a color may be text (`"#rrggbb"`), and an
  unknown one or an unknown theme name gives a warning.
- The docs were wrong in two places: `flexShrink` is 0 without a value, and the singleton is `Attr`,
  not `Tui.Attr`.
- For slice 15: `x` and `y` are written relative to the parent and read as a place on the screen, so
  `item.x += 1` jumps. A `Repeater` makes all delegates anew for every change of `model`.

### Slice 11 — TUI widgets (2026-12-26)

- Read in full at `ca398dc`, without agents. 25 findings, 4 of them from slices 9 and 10: 1 critical,
  4 high, 15 medium, 5 low. All reproduced with the buffer terminal, those of the default skin by
  drawing 21 documents with both skins.
- R11-3 fixed at once: a `RadioButton` asks for its set each time. `tests/tui/test-tui-radio-move.js`
  crashes the old build.
- Checks: full suite 367 tests, 0 failed, 3 skipped; the radio tests under AddressSanitizer without
  a report.
- R11-1, R11-2 and R11-4 to R11-25 fixed as one batch. The findings were the same in many widgets
  because the code was there many times, so it is there once now: `TuiRowView` is the base of
  `List`, `SelectionList`, `Table` and `Tree`; a widget draws its look in one function, for itself
  and beside children; the QML twins ask their host for rows, styles and cells. The rules are in
  `lib/tui/CLAUDE.md`.
- New tests: `test-tui-widget-frame.js`, `test-tui-row-index.js`, `test-tui-radio-set.js`,
  `test-tui-tree-cursor.js`, `test-tui-text-cells.js`, `test-tui-viewport.js`,
  `test-tui-label-lines.js`, `test-tui-skin-twins.js`, `test-tui-mouse-buttons.js`,
  `test-tui-small-widgets.js` and `test-tui-terminal-view.js`, all in `tests/tui/`. Each fails on
  the old build. `test-tui-skin-twins.js` draws 21 documents without a skin, with a child and with
  `DefaultSkin`, and compares the bytes.
- Checks: full suite 378 tests, 0 failed, 3 skipped; 179 terminal and serve tests under
  AddressSanitizer and UBSAN without a report (`test-serve-slow-peer.sh` left out as before).
  `test-serve-protocol.sh` is over its memory limit there: the sanitizer holds freed memory. With
  `quarantine_size_mb=1` it passes, and in the normal build the memory grows by 0 to 1.6 MB, 16 are
  allowed. All examples in `examples/tui/` drawn at two sizes with the old and the new build: only
  the changes below. A frame of a `ScrollView` with 10000 lines takes 2.1 ms, 6.7 before. **Not
  checked by hand in a real terminal.**
- Behaviour changes: `border` and `padding` of a widget move its content inside; a `TextEdit`
  scrolls sideways, and Tab leaves a read-only one; only the left mouse button presses a widget;
  the view of a `ScrollView` follows the focus; `RadioSet.changed()` comes only for changes by the
  user; a `Label` with `\n` takes several rows without `wrap`; a `Canvas` keeps its drawing when its
  size changes, and its `fg` and `bg` take effect; a `Tree` keeps its cursor on the same node.
- Smaller ones: `currentIndex`, `cursorPosition` and `scrollY` may be set before the model, the text
  or the content is there; a `Checkbox` is one cell narrower; the `text` of a `TextEdit` has `\n`
  for CR LF; `maximumLength` counts an emoji as two; new lines in a `Terminal` do not move the
  history that is looked at; `drawCell()`, `p.cell()` and `p.fill()` take the character as text;
  `currentNodeChanged` is new; a hidden `Spinner` stands still; `DefaultSkin` has no entries for
  `Hbox`, `Vbox` and `Stack`, which never had an effect.
- For slice 15: `_paintStyled` is there twice in `lib/tui-qml`. The text of the last column in a
  `ScrollView` is under the scroll bar.

### Slice 12 — logging and `Qore` singletons (2026-12-26)

- Read in full at `5a89eda`, without agents. 26 findings: 3 critical, 8 high, 11 medium, 4 low. All
  reproduced, except the leak in R12-25, which is from the code. R12-7 and R12-8 are in `lib/tui`:
  the message handler chain, left over from slice 11.
- R12-1 to R12-3 fixed at once: `removeTree()` refuses an empty path, a file and a link; `Crypto`
  takes the random numbers of the operating system; the logger is never destroyed.
  `tests/test-crypto-random.js` and `tests/test-log-exit.js` fail on the old build.
  `tests/test-fs-remove-tree.js` was not run there, because it would remove files; R12-1 was seen in
  a folder made for that.
- R0-3 does not come any more: 240 runs, 24 at a time.
- Checks: full suite 381 tests, 0 failed, 3 skipped (`test-examples.js` failed once, because
  `examples/find.js` walked through a link loop made for R12-18 in `/tmp`; it passes without that);
  the log and singleton tests under AddressSanitizer and UBSAN without a report;
  `lib/log/tests/check-standalone.sh` passes.
- R12-4 to R12-26 fixed, with the ten behaviour changes that were agreed. Decided on the way:
  - Records carry `via`, the backends that logged them while they handled another one. No backend
    gets its own, which ends the loops of R12-4 and R12-10, also between two backends.
  - A message handler of an `InlineRegion` is never taken away. It gives the records to `Log`
    through a property of the application, since `lib/tui` does not link QoreLog.
  - An unknown syslog `facility` still falls back to `local0`, as documented, with one warning.
  - The `line` format of the `NetworkBackend` has the date too: it is the one of the file.
  - New: `seq` in the records and `Log.history(from)`, `atYEnd` of `Viewport`/`ScrollView`,
    bounds up to 2^53 for `Crypto.randomInt()`.
  - A log level from a peer that is not known is now an exception in the backend.
    `applyLogFilter()` catches it, or the limits of the peer would not have been set again.
- Measured on the desktop: a new record in a `LogView` with 4096 of them takes 0.4 ms instead of
  43 ms. Memory with a client that sends an endless line: 25 MB instead of 350 MB.
- `exit()` with a name that is still being looked up waits for that, up to the timeout of the
  resolver. It did before too, Qt waits for its lookup.
- Checks: full suite 386 tests, 0 failed, 3 skipped, then after two last corrections once more
  with 1 failed (`test-http-limits.sh`, R3-23; three times alone it passes); 33 tests of the logs,
  singletons and views under AddressSanitizer and UBSAN without a report; `check-standalone.sh`
  passes. New: `test-log-values.js`, `test-lognet-end.js`, `test-fs-tree.js`,
  `test-tui-logview-lines.js`, `test-tui-inline-log.sh` and cases in the QtTest suites. On the old
  build they fail, except `test-fs-tree.js`, which was not run there: its copy would not end.

### Slice 13 — CLI and remaining JS libraries (2026-12-26)

- Read in full: `cli.js`, `cli-tui.qml`, `cli-view.qml`, `modal-host.js`, `qr.js`, `test.js`; the
  examples on top of them, `CliView.qml` and `docs/wui/cli-web.md` for what they rely on. No agents.
- 30 findings, each with a repro in the scratch folder, two critical ones fixed at once:
  - R13-1: an index counts only in the last print of the same node, else "print or find first".
  - R13-2: `export` leaves a value with a line break out, with a comment line that names the
    field. Quoting (R13-5) can bring it back.
  Tests in `test-cli.js`; both fail on the library from before.
- The tables of `qr.js` were compared with the published ones, and the normal terminal picture
  module by module with the matrix.
- R13-3 to R13-31 fixed, with the ten behaviour changes that were agreed. Decided on the way:
  - A value with a line break is exported again, in quotes with `\n`. This replaces the comment line
    of R13-2.
  - Free-form verbs (`params: []`) get `opts.args` without the quotes and, new, `opts.rawArgs` as
    typed. `cli.quote()` puts back the quotes that a shell took; `rtt-cli.js` and `cli-admin.js`
    need it.
  - A backend may have `begin()`; only the SQL one does. In a transaction of the script it starts
    none and says how many rows were written.
  - An `add` form shows `(none)` for an enum until one is chosen.
  - `TuiScreenBase::createItem()` makes an item whose signals are connected before
    `Component.onCompleted` runs (R13-8). `quitOnInterrupt: false` leaves the end of the program to
    the handler of `interrupted` (R13-31); the default is as before.
- Checks: full suite 390 tests, 0 failed, 3 skipped; 25 tests of the CLI, REPL, modals and QR codes
  under AddressSanitizer and UBSAN without a report. New: `test-test.js`, `test-cli-view-form.js`,
  `test-cli-modal-host.js`, `test-cli-ctrlc.sh`, `docs/qorejs/15-cli.md`, and cases in the CLI, QR,
  REPL and installation tests. On the old code the new and extended tests fail; the installation
  test was not run there.
- Parked for slice 15: a verb that returns a promise prints `[object Promise]` and its failure is
  not seen; one session (`cwd`, indices, `js` mode) per tree, shared by all who hold it.

### Slice 14 — tests, examples, docs, packaging, CI (2026-12-26)

- Read in full: the build files, `packaging`, `buildroot`, `scripts`, `release.yml`, the test runner.
  Tests, examples and docs were checked with scripts, not read line by line.
- 21 findings, none critical. All seen in a run, except R14-4, R14-8 and R14-11, which are from the
  files.
- How it was checked:
  - Suite with a coverage build (clang), with a build without any plugin, and with a wrapper that
    records every exit code. No run has left a crash with the system since the fixes of slice 12.
  - Functions the suite never calls were called by hand.
  - Debian package built: `check-deb.sh` passes, `lintian` has no errors. The package was not
    installed; `smoke.sh` needs that for `qoreml`.
  - Buildroot 2026.11: configuration, variables and `legal-info` of the package.
  - Docs: links, anchors, options, environment variables, names of the API, syntax of all 161 code
    samples. Every QML example ran headless for four seconds under `qorejs` and `qoreml`.
- Not checked at the review: CI itself, arm64 and armhf, installing the package.
- R14-1 to R14-21 fixed, with the six changes that were agreed, and R3-23, which would have failed
  the new CI now and then. Decided on the way:
  - `buildroot/` is an external tree. The checksums of its Qt packages are for Qt 6.11.3, the
    version of Buildroot 2026.11; with another one the download stops until they are added.
    Qt HttpServer is under the GPL-3.0; the option and the docs say so.
  - The recipe had one more error, found by building it: Buildroot builds in the source folder,
    and our `GLOB`s then take generated files for sources (`SUPPORTS_IN_SOURCE_BUILD = NO`).
  - R0-2 / R14-10: shell tests with `script(1)` go through `tests/tui/script.sh`, which ends the
    test when the program does not exit with 0.
  - R3-23: `QWebSocket::close()` writes before it notes that it closes. Over TLS that reads the
    next fragments at once, and their error takes the place of the first. `ClosingCause` corrects
    the code when a message had begun; the reason text of Qt is part of the test.
- Checks:
  - Full suite 398 tests, 0 failed, 3 skipped, in about a minute and a half; in a build without
    plugins 0 failed, 145 skipped.
  - The jobs of `ci.yml` in a clean Debian 13: 1 failed, `test-qstorageinfo.js`,
    because `/` was no mount there; where it is one, as in Docker, it passes.
  - Buildroot 2026.11, aarch64: Qt, the three new packages and qorejs with all plugins built,
    `legal-info` passes. Under QEMU every plugin loads, the TUI draws, and the JS tests pass on
    Qt 6.11.3 except for what QEMU itself changes. No image was started on a board.
  - R3-23 under load: wrong in 0 of 272 runs, before in 11 of 302.
  - 36 tests of the touched areas under AddressSanitizer and UBSAN without a report;
    `test-http-limits.sh` fails there by its memory limits only.
  - On the old build the new tests of R14-1, R14-2, R14-6 and R14-15 fail.
- Quirk #41 (late-written documents) is in Qt 6.11.3 already; `test-device-local.js` ran into it.
- Not checked: `ci.yml` and `release.yml` on GitHub, no remote of this clone is there; arm64 and
  armhf packages; the serial functions with a real adapter.

### Slice 15 — cross-cutting (started 2026-12-26)

- Method: (a) layering by link dependencies and includes; (b) duplicated code by script;
  (c) the script API by reflection; (d) the fixes of slices 1 to 14 read a second time (13,000 new
  lines since each slice was read); (e) the suite under AddressSanitizer and UBSAN and the clang
  analyzer again; (f) the parked ideas.
- (a) Clean: no QtQuick, no private Qt headers, plugins link `libqore-core` only, `qoreml`, `Tui`,
  `Log`, `Wui` none of ours. `lib/qore-qml` uses the header-only `js-bytes.h` on purpose.
- (b) 282 duplicated lines in `lib` and `app`: `repl-tui.qml` / `cli-tui.qml` (64),
  `js-keys.h` / `tui-keys.h` (36), `device-client.js` / `wui.js` (44), `Label.qml` / `List.qml` (31).
- (c) 53 classes, coherent. Differences: errors come as `error` (`WebSocket`, `RttSession`) or
  `errorOccurred` (all others), `listen()` returns the port (`HttpServer`) or a bool
  (`QTcpServer`), `readLine()` of sockets, serial port and process takes no maximum.
- (d) All 14 read again. One new finding, in slice 13 (character width in the CLI).
- (e) AddressSanitizer and UBSAN: 398 tests, no report. Nine tests failed because of the tool: five
  compare memory growth, four preload a library (without the check of the link order three of those
  pass, the fourth compares memory growth too).
- (e) ThreadSanitizer, for the first time: 37 tests of workers, sessions, signals, log and SQL, no
  race in our code. Not built for it: D-Bus, Bluetooth, serial, J-Link.
- (e) Clang analyzer: 7 reports, 3 in Qt headers or seen in slice 0, the other 4 false.
- (f) Parked ideas that became findings: R15-1, R15-4 to R15-10, R15-12.
- (f) Proposed to drop: `exit()` in a worker ends the process (to be documented); `x` and `y`
  (documented); skipping frames for a slow peer (it is dropped, tested); `perViewer` changed at
  runtime and nested routes per viewer; `phyOf` (an entry goes when the link ends); `Shift` guessed
  from a US keyboard; line drawing, query answers and cursor key mode in the emulator; one session per
  CLI tree; `lib/bluez-*.js` beside the elements (the docs should recommend the elements); the other
  duplicated code, which belongs to separate libraries.
- (f) Proposed for later, with a plan: a `Repeater` that keeps its delegates when the model changes.
- R15-1 to R15-11 fixed, with the six changes that were agreed. Decided on the way:
  - R15-1: `HttpServer.setKeepAliveTimeout(seconds)`, 60 by default, the name Qt has since 6.10.
    Every byte buys a millisecond: a slow, steady upload goes on, a byte now and then does not keep
    the place. A client that does not read its file for that long goes too; that was not in the
    proposal. When the files run out, idle connections go first, so a new client is served.
  - R15-2: `acceptError` never comes from Qt in this case, so the guard looks at the number of each
    new descriptor (`accept-guard.h`) and keeps up to 16 files in reserve. `lib/log` has its own
    copy, it must not depend on qore-core.
  - R15-3: V4 has no `\p{...}`, so the CLI asks the `Tui` module for widths instead of having a table.
  - R15-4: `dispatchOk()` and `replay()` have `pending`, a promise of the end; the web view shows
    "…", then the result, unless the user has gone to another page.
  - R15-5: errors in timers and signal handlers of a worker still only go to stderr.
  - R15-6: `Log.addBackend()` and `Log.callbackBackend()` throw in a worker. A worker takes 3.3
    instead of 2.4 ms to start.
- `test-cli-tui.sh` failed once in a full run: it typed after a fixed 0.8 s. It and
  `test-cli-view.sh` now wait for the first screen.
- Checks:
  - Full suite 402 tests, 0 failed, 3 skipped. The new tests fail on the old code.
  - 41 tests of the touched areas under AddressSanitizer and UBSAN, 36 under ThreadSanitizer: no
    report. `test-http-limits.sh` fails under the latter by its memory limits only.
  - The build without plugins (34 tests, 12 skipped), QoreLog alone, and a cross build for aarch64
    with Qt 6.11.3, which has code of its own for the time limit; that build was not run.
- The scroll bar and the popup were checked later (2026-12-27), in tmux and in a real xterm with key
  and mouse events: both as described. The text in `examples/tui/tui-popup.qml` was one column too
  long for its popup, which is wider now.
