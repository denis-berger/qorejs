# 030 — Global code review

Status: **in progress** — slice 0 done, slice 1 next. Baseline commit: `bb7b308`.

Whole-project re-review, partitioned by subsystem because one pass over ~61k
lines of production code would only skim. One slice per session; this file
carries the state between sessions.

## Slices

Riskiest first. "Reviewed at" is the commit whose full content was read; later
changes to a finished slice need only a diff review from there.

| # | Slice | Paths | Lines | State | Reviewed at |
|---|---|---|---|---|---|
| 0 | Baseline: tests, sanitizers, static analysis | everything | - | done | `5b0c9f7` |
| 1 | Remote/serve hosts, authz, TLS, device seam | `app/qorejs` (incl. `wasm/`), `app/qorejs-ca`, `lib/device-*` | 7.3k | open | |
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
