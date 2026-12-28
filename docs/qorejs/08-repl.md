# The REPL

`qorejs -i` (or `--interactive`) drops you into an interactive read-eval-print
loop over the same engine and globals as a script. It has two front-ends, picked
automatically:

- **Interactive TTY** (both stdin and stdout are a terminal) → the **Tui
  front-end**: real line editing, history, search, completion.
- **Piped / non-TTY** → the **cooked-mode reader**: kernel line editing only
  (Backspace, Ctrl-W, Ctrl-U, Ctrl-D), no arrows or history. The test-friendly
  fallback. The end of a pipe ends the session: the last line needs no newline,
  and the exit code is 0 unless a line called `exit(n)`.

Both are event-loop-native: async output (timers, promises, signals) interleaves
correctly, and `exit()` / `Qt.quit()` work.

## Editing (Tui front-end)

- Arrows / Home / End / Backspace, plus Emacs/readline chords:
  `Ctrl-A` / `Ctrl-E` (line start/end), `Ctrl-B` / `Ctrl-F` (back/forward char),
  `Ctrl-U` (kill to start), `Ctrl-K` (kill to end), `Ctrl-W` (kill word back).
- **`Up` / `Down`** — recall history. History persists per-line (JSON) to
  `~/.config/qorejs/history`.
- **`Ctrl-R`** — reverse-incremental search: type a query, each distinct match
  echoes to the transcript, `Ctrl-R` cycles to older matches, `Enter` recalls,
  `Esc` / `Ctrl-G` aborts.
- **`Tab`** — completion (below).
- **`Enter`** — evaluate the line; multi-line blocks continue under a `... `
  prompt until braces/parens/brackets balance.
- **`Ctrl-C`** — drop what is typed, an unfinished block too; on an empty line, quit.
- **`Ctrl-D`** (or `.exit`) — quit, abandoning pending async (Node-like).

Dot-commands: `.exit` / `.quit`, `.help`.

## Completion and signatures

**`Tab`** completes the identifier at the cursor:

- against the **global object**, or
- the **members of a dotted base** (`obj.<Tab>`), including — for wrapped Qt
  classes/instances — public methods, readable properties, and enum names
  recovered from the meta-object. So `QFile.<Tab>` and `f.<Tab>` (on a
  `new QFile`) both list real members. Ambiguous completions extend the common
  prefix inline and list candidates `ls`-style.

**Signature help.** When `Tab` yields no completion because the cursor is
*inside a call*, the REPL lists the matching overloads — `bool open(int)` for
`f.open(`, or the constructors (`QFile()`, `QFile(QString)`) for `new QFile(`.
Signatures are type-only (moc normalizes types and drops parameter names).

## The `repl` global

The shared evaluation core is exposed as the global `repl`, so a custom
front-end (telnet, socket, embedded) reuses the same evaluator that drives
`-i`:

| Method | |
|--------|---|
| `repl.evaluate(src)` | evaluate a snippet; returns a display string (`""` for `undefined`, `Promise { <pending> }` for a thenable). |
| `repl.evaluateLogged(src)` | → `{ result, log }`, where `log` is the `console.log` / `print` output captured *during* this eval. |
| `repl.isComplete(src)` | `bool` — braces/parens/brackets balanced and not mid-string/comment. |
| `repl.complete(text, cursor)` | → `{ start, prefix, common, candidates }`. |
| `repl.signature(text, cursor)` | → `{ callee, signatures }`. |

`evaluateLogged` is what lets a remote front-end echo a connection's own
`console.log` over the transport (only synchronous output is attributed; later
async settlement still hits host stdout).

## Launching a TUI from the prompt — the `tui` global

On the Tui front-end (interactive TTY only) the REPL also exposes a `tui`
global. `tui.open(url, props)` swaps the prompt for a full-screen TUI document,
runs it against the **live engine state** built at the prompt, and resolves a
Promise with its result:

```js
> var Sql = require('qore:sql'); var db = new Sql.QSqlDatabase("QSQLITE")   // built at the prompt
> tui.open("db-browser.qml", { db: db }).then(function (row) {
...   console.log("picked " + row)
... })
Promise { <pending> }
```

The prompt disappears, the document takes the whole terminal (alt-screen), and
when it finishes the prompt returns with the scrollback intact.

**The modal contract** — a document loaded this way must:

- declare `signal done(var result)` and emit it **exactly once**, funnelling
  every close path (OK / Cancel / Esc / click-outside) through one emitter;
- **never call `Qt.quit()`** — that ends the REPL process, not the modal. Signal
  `done` and let the host tear it down.

This is the same contract `examples/dialog.qml` documents for the
launch-from-a-script case. See `examples/repl-picker.qml` for a working one.

| | |
|---|---|
| `tui.open(url[, props])` | → Promise. `props` become the component's initial properties. |
| `tui.close()` | tear the live modal down from the host side; rejects its promise. |
| `tui.busy()` | `bool` — a modal is live. |

Details worth knowing:

- **Names resolve like a shell argument**: an explicit `file:`/`qrc:` URL or an
  absolute path passes through; a bare name is looked up in the working
  directory first, then the engine's QML import paths. (There is no
  `__filename` at a prompt to anchor a relative path against.)
- **Nesting is refused.** A second `tui.open` while a modal is live rejects.
- **`Ctrl-C` cancels the modal**, not the session; the promise rejects with
  `"tui.open: interrupted"`. It also rejects when the document is destroyed from elsewhere.
- **Output logged while the modal holds the screen is buffered**, not written
  over its frame — it replays into the scrollback when the prompt returns.
- **Cooked mode has no `tui`.** Piped/non-TTY sessions, telnet and embedded
  console front-ends run the same `repl` core but cannot host a modal, so
  feature-detect with `typeof tui !== "undefined"`.

## Notes

- See also: `examples/telnet-repl.js` (socket-REPL in JS), `examples/sqlite-repl.js`,
  and `examples/embed/console-server.cpp` (socket-REPL in C++).
