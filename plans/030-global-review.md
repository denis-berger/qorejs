# 030 — Global code review

Status: **in progress** — slice 0 (baseline) running. Baseline commit: `bb7b308`.

Whole-project re-review, partitioned by subsystem because one pass over ~61k
lines of production code would only skim. One slice per session; this file
carries the state between sessions.

## Slices

Riskiest first. "Reviewed at" is the commit whose full content was read; later
changes to a finished slice need only a diff review from there.

| # | Slice | Paths | Lines | State | Reviewed at |
|---|---|---|---|---|---|
| 0 | Baseline: tests, sanitizers, static analysis | everything | - | in progress | |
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

## Status record
