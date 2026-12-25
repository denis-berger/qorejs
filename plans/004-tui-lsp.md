# Syntax Highlighting / LSP for the TUI editor

> **Status: designed (2026-07-16), nothing implemented.** Supersedes the old
> feasibility stub. Two features, one rendering seam: a `highlights` span
> property on `TextEdit` carries *both* syntax-highlight spans (local JS
> tokenizer) and LSP diagnostics (external `qmlls` over JSON-RPC). The LSP
> client is pure JS over the existing `QProcess` binding — zero C++ additions
> beyond the `TextEdit` property.

## Context

The live editor (`examples/tui/live-editor/`) shows source in a plain
`TextEdit` — one color, no feedback until the preview reloads. Two upgrades,
in increasing ambition:

1. **Syntax highlighting** — color tokens locally (keywords/strings/comments/
   numbers). No external dependency.
2. **LSP** — talk to a language server (`qmlls` for QML) for *diagnostics*
   (errors as you type), *completion*, and *hover*. Dev-host feature; the
   server will not be on an embedded target.

Both paint per-character style overlays over editor lines, so they share one
framework seam and one design.

## What the codebase already gives us

- **Per-cell styling + the span painter are done.** `TuiPainter::styledText(col,
  row, s, base, spans)` (`tui-painter.h:48`) draws a line with per-character
  `StyleSpan` overlays ({start, length, fg, bg, attrs}, UTF-16 index space,
  wide-glyph/surrogate safe). Landed with `plans/done/017-tui-styled-text.md`;
  `Label.spans` and `List.highlightRanges` already use it, and `label.cpp`'s
  `parseSpans()` shows the QVariantList→StyleSpan parse.
- **`TextEdit` paints line-per-row with a single base style** (`textedit.cpp`:
  both the fast path and the Model-B appearance path do `p->text(0, r,
  lines[lineIdx], s.fg, s.bg, s.attrs)`). Swapping in `styledText` per line is
  the whole rendering change.
- **Cursor/viewport plumbing is exposed** — `cursorRow`/`cursorCol` properties
  and `scrollOffset()`, enough to position a completion popup at the cursor.
- **Overlay UI exists** — `Popup` + `List` cover the completion menu; no new
  widget needed.
- **Process transport exists** — the `QProcess` binding (dual-exposed, JS and
  QML) with `readyReadStandardOutput`, and `ArrayBuffer.prototype.toString()`
  for bytes→UTF-8. An LSP client needs nothing else.
- **Test harness exists** — `tests/tui/test-tui-styled-text.sh` shows the
  pattern: render on a pty (`script -qc`), `COLORTERM=truecolor`, grep raw SGR
  sequences for deterministic colors.

## V4 constraints that shape the design

- **No `async`/`await`** (quirk #2) — the client is callback/`.then`-shaped.
  JSON-RPC id-matching is a plain pending-map; server-push notifications
  (diagnostics) are plain callbacks. No loss.
- **Swallowed `.then` throws** (quirk #17) — client callbacks must route errors
  to an `onError` hook, never rely on an uncaught throw being visible.
- **LSP positions are UTF-16 code units** (the protocol default) — exactly
  `QString` indexing and exactly `StyleSpan.start/length` space. Offsets need
  **no conversion** anywhere in the chain. (Do not negotiate
  `positionEncoding: utf-8` in `initialize` — utf-16 is what we want.)

## Design decisions

### D1 — `TextEdit.highlights`: the one framework change

```
Q_PROPERTY(QVariantList highlights ...)   // [{row, start, length, fg?, bg?, attrs?}, ...]
```

- Flat list, row-keyed maps, same span shape as `Label.spans` plus `row`.
- Parsed once on assignment into `QHash<int, QList<TuiPainter::StyleSpan>>`;
  paint stays cheap (per visible line: hash lookup, `styledText` when non-empty,
  plain `text` otherwise).
- Purely visual: no layout, no cursor, no text mutation. `scheduleRender()` on
  set; spans do NOT move on edit — the producer re-tokenizes on `textChanged`
  (stale spans for one debounce tick are acceptable, same footgun `Label.spans`
  documents).
- Applies in both paint paths (fast + appearance); the appearance reads spans
  through a host accessor like it reads `lines()`.
- The framework stays language-agnostic: it renders spans, it never tokenizes.

### D2 — Syntax tokenizer: plain JS, lives with the example

A `.pragma library` char-scanner (`examples/tui/live-editor/highlight-js.js` or
similar), not C++, not a framework module:

- Token classes: line/block comments, `'`/`"`/`` ` `` strings, keywords,
  numbers. Punctuation/identifiers stay base-styled. Regex literals: skipped
  (division ambiguity not worth it here).
- **Cross-line state** (open block comment, open template literal) carried
  through a per-line loop over the full document — full re-tokenize on change.
  Editor documents are small; incremental tokenization is a non-goal.
- Colors chosen in JS (the tokenizer maps class→fg). The framework never sees
  token classes, only resolved spans.
- QML and JS are close enough that one tokenizer covers both to start; keyword
  list is data.

### D3 — LSP client: pure-JS module over `QProcess`

`lsp-client.js` — a framework-agnostic CommonJS module (peer of the `repl`-core
pattern: knows nothing about Tui; the editor glue lives in the example):

- **Spawn**: `new QProcess()` running `qmlls` (path + args from the host;
  `-I <path>` import dirs so `import Tui` resolves against `build/qml`).
- **Framing**: `Content-Length: N\r\n\r\n{json}` over stdio. One receive
  buffer; parse header, wait for N bytes, `JSON.parse`, repeat. Write side is
  the mirror.
- **RPC**: `request(method, params) -> Promise`, `notify(method, params)`,
  `onNotification(method, cb)`. Pending map keyed by id.
- **Lifecycle**: `initialize` → `initialized`; `shutdown` → `exit` on close;
  kill on timeout.
- **Document sync: full only.** `didOpen` with the whole text; `didChange`
  (TextDocumentSyncKind.Full) with the whole text, debounced (~200 ms timer,
  reset per keystroke). Incremental sync is real complexity for zero benefit at
  these file sizes.
- **Degrade clean**: server binary missing / crashes → client emits one status
  callback and goes inert. The editor must work identically without it.

Protocol subset (all that rungs 2–5 need):

| Direction | Method | Rung |
|---|---|---|
| → | `initialize` / `initialized` | 2 |
| → | `textDocument/didOpen` / `didChange` (full) | 2 |
| ← | `textDocument/publishDiagnostics` | 2–3 |
| → | `textDocument/completion` | 4 |
| → | `textDocument/hover` | 5 |
| → | `shutdown` / `exit` | 2 |

### D4 — Diagnostics render through the same seam

Editor glue merges two span sources into one `highlights` assignment:
syntax spans first, then diagnostic spans (error range → `AttrUnderline` +
red fg; warning → yellow). `styledText` applies spans in list order over the
base, so later diagnostic spans win where they overlap syntax spans — append
order IS the priority mechanism (verify in rung 0's test; if overlap semantics
turn out attr-OR-only for fg, split ranges in the JS merge instead — still no
C++ change).

Plus a one-line status strip under the editor: first diagnostic message for the
cursor line (`Label`, already exists).

### D5 — Tests use a scripted fake server

CI never depends on `qmlls`. The client test speaks to a **fake LSP server** —
a small qorejs JS script reading stdin, answering `initialize`, and pushing a
canned `publishDiagnostics` — deterministic framing/handshake/callback
coverage, run by `tests/run-tests.sh` like any other test. A separate
opt-in/skipping test may exercise real `qmlls` when present on the dev host
(pattern: `command -v qmlls || SKIP`, like the `script` guard in
`test-tui-styled-text.sh`).

## Rungs (each lands independently, in order)

- **Rung 0 — `TextEdit.highlights` (framework).** Property + hash parse +
  `styledText` in both paint paths. Pty regression test à la
  `test-tui-styled-text.sh` (readOnly TextEdit, two spans on two rows, grep
  SGR; also pins the D4 overlap-order assumption). Doc touch:
  `docs/tui/03-widgets.md` + `06-text-input.md`. ~half day.
- **Rung 1 — JS tokenizer (example).** `highlight-js.js` scanner; EditorPane
  re-tokenizes on `textChanged` and assigns `highlights`. Versionless imports
  cleanup in the touched `.qml` (repo rule). ~half day.
- **Rung 2 — `lsp-client.js` core.** Spawn/framing/RPC/lifecycle/full-sync +
  `publishDiagnostics` callback. Fake-server test. ~1 day.
- **Rung 3 — editor diagnostics.** Merge diag spans + status strip; wire qmlls
  import paths; degrade-clean path. ~1 day.
- **Rung 4 — completion.** Ctrl-Space → `textDocument/completion` → `Popup` +
  `List` at cursor cell; Enter inserts, Esc dismisses. Needs an editor-level
  key hook, not a framework one (the example's Screen `keyPressed` or an
  `Input`-style signal on TextEdit if it proves necessary). ~1–2 days.
- **Rung 5 — hover (optional).** Cursor-idle timer → `textDocument/hover` →
  Popup with markdown-ish plain text. Cut freely.

Stop-line: rungs 0–3 are the worthwhile core (highlighting + live errors).
4–5 only if the editor sees real use.

## Non-goals

- Shipping `qmlls` on embedded targets (dev-host feature; editor degrades).
- Incremental document sync, incremental tokenization.
- Multi-document sessions, go-to-definition, formatting, rename.
- A C++ `Qore.Lsp` plugin — the JS client over `QProcess` is the point: it
  stress-tests the existing bindings, per the "examples are framework
  stress-tests" convention, and adds zero framework weight.
- Remote LSP (device editor ↔ host server) — transport-agnostic by nature,
  revisit only alongside `plans/009-tui-remote.md` if ever needed.
