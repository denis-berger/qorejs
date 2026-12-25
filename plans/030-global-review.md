# 030 — Global code review

Status: **in progress** — slices 0-1 done, slice 2 next. Baseline commit: `bb7b308`.

Whole-project re-review, partitioned by subsystem because one pass over ~61k
lines of production code would only skim. One slice per session; this file
carries the state between sessions.

## Slices

Riskiest first. "Reviewed at" is the commit whose full content was read; later
changes to a finished slice need only a diff review from there.

| # | Slice | Paths | Lines | State | Reviewed at |
|---|---|---|---|---|---|
| 0 | Baseline: tests, sanitizers, static analysis | everything | - | done | `5b0c9f7` |
| 1 | Remote/serve hosts, authz, TLS, device seam | `app/qorejs` (incl. `wasm/`), `app/qorejs-ca`, `lib/device-*` | 7.3k | done (R1-14, R1-15 carried over) | `1784403` |
| 2 | Core + runtime | `lib/qore-core`, `lib/qore-runtime`, `app/qoreml` | 4.0k | open | |
| 3 | Network + HTTP server | `lib/qt-bindings/{network,httpserver,lognet}` | 3.1k | open | |
| 4 | WUI C++ | `lib/wui` except `web/` | 4.6k | open | |
| 5 | Browser side | `lib/web`, `lib/wui/web`, `lib/cli-web` | 3.4k | open | |
| 6 | D-Bus + BlueZ scripts | `lib/qt-bindings/dbus`, `lib/bluez-*.js` | 3.4k | open | |
| 7 | Bluetooth + J-Link | `lib/qt-bindings/{bluetooth,jlink}`, `lib/ble-frames.js` | 6.4k | open | |
| 8 | Core bindings, SQL, serial | `lib/qt-bindings/*.{h,cpp}`, `sql`, `serial` | 3.3k | open | |
| 9 | TUI terminal layer | `lib/tui/{terminal,vt,input,render}` | 3.9k | open | |
| 10 | TUI item/screen core | `lib/tui/*.{h,cpp}` | 6.4k | open | |
| 11 | TUI widgets | `lib/tui/widgets`, `lib/tui-qml` | 7.7k | open | |
| 12 | Logging + `Qore` singletons | `lib/log`, `lib/log-view`, `lib/qore-qml` | 3.8k | open | |
| 13 | CLI + remaining JS libs | `lib/cli.js`, `lib/cli-*.qml`, `lib/modal-host.js`, `lib/qr.js`, `lib/test.js` | 3.2k | open | |
| 14 | Test gaps, examples, docs drift, packaging, CI | `tests`, `examples`, `docs`, `buildroot`, `packaging`, `cmake`, `scripts`, `.github` | sampled | open | |
| 15 | Cross-cutting: layering, duplication, API consistency, parked findings | everything | - | open | |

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
| R0-1 | high | `lib/qore-runtime/runtime-setup.cpp` (`makeRuntime`) | Crash at exit (SIGSEGV or SIGABRT) with an `XMLHttpRequest` in flight. The engine is never deleted, so its network thread outlives `QCoreApplication` and dispatches events with no application object. Replaces the script's exit code with 134/139. | open (fix in slice 2) |
| R0-2 | medium | `tests/tui/test-wui-rung0.sh` (`origin_check`) | Ignores the client's exit status and greps only its output, so R0-1 crashed inside a passing suite. Check other helpers for the same pattern. | open (slice 14) |
| R0-3 | low | `tests/test-lognet.js` | Intermittent: 0 of 2 records received after 900 ms. Cause unknown. | unconfirmed (slice 12) |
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
| R1-14 | medium | serve hosts, `js-http-server.cpp` (`send`) | No backpressure: a peer that stops reading grew the host by about 7.5 MB/s on a fast stream, without limit. Needs `bytesToWrite` from the binding. | open (with slice 3) |
| R1-15 | medium | `remote-state-host.js`, `serve-web-host.js` | The generated-module temp dir is never removed (the engine is leaked at exit). 189 `qorejs-*` directories were in `/tmp`. | open (with R0-1) |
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
