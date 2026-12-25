# `rtt` — folding the RTT tooling into a hierarchical CLI

> **Status: BUILT (2026-08-04), all three rungs.** Successor entry to
> `plans/done/022-rtt-terminal.md`'s closing "NEXT (idea, not started)". Adds one
> example (`examples/rtt-cli.js`), a small extension to `lib/cli.js` (custom
> verbs on container nodes + verb help text + the typed `dispatchOk`), and
> retires `examples/rtt-tui.js` into a verb. No change to `Qore.JLink`; one
> unrelated runtime fix fell out (see "What changed on the way").
>
> ## What changed on the way
>
> 1. **`require()` did not strip a shebang** (`lib/qore-runtime/require.cpp`) —
>    only the script runner did. So an executable tool with
>    `#!/usr/bin/env qorejs` was un-`require`-able (`SyntaxError: Expected token
>    '}'` from inside the CommonJS wrapper), which is exactly how the tests here
>    drive the verbs in-process. Fixed the same way `runner.cpp` does it: rewrite
>    the line to `//` so stack-trace line numbers survive.
> 2. **`probe` opens BEFORE it reports the library rows**, the reverse of §The
>    verbs. `libjlinkarm.so` is loaded once per PROCESS and the first load wins
>    (`JlinkApi::load` returns early when `m_loaded`), so `jlinkAvailable()`
>    would resolve the DEFAULT search and pin the wrong library before a
>    configured `library-path` was ever seen. Consequence worth knowing: a pinned
>    path that fails to load still reports whatever the default search then
>    finds — the `error` row is what names the pin failure, and it is also what
>    makes the "absent library" case testable on a machine that HAS one (the pin
>    is authoritative, so the open never reaches real hardware).
> 3. **`exec`'s command is `cmd=` plus every remaining BARE word, joined.** The
>    tokenizer has no quoting, so `exec cmd=kernel version` arrives as
>    `cmd="kernel"` + a loose `"version"`. Joining makes `exec kernel version`,
>    `exec cmd=kernel version` and `exec kernel version timeout=500` all mean the
>    same thing.
> 4. **`cli.dispatchOk` is now public.** A one-shot host derives its exit code
>    from the envelope's `ok`; the alternative — sniffing the rendered text for a
>    `failure` prefix — is the exact thing `lib/cli.js`'s own comment warns
>    against.
> 5. **`tui` from inside the modal shell** was refused at rung 1 and is now
>    BUILT (2026-08-05) on a generic `lib/cli.js` modal seam — see §`tui` below.
> 6. **`/channel` was not built** (§The tree marks it rung 3, "earns its place
>    only once more than two channels are in play"). Two channels are still all
>    that is in play.
>
> Landed as: `examples/rtt-cli.js`, `tests/test-rtt-cli.js`,
> `tests/test-rtt-cli-tap.sh` + `tests/rtt-fake-feed.js`, extended
> `tests/test-cli.js`, `tests/tui/rtt-tui-check.js` re-pointed at the `tui` verb,
> `examples/rtt-tui.js` deleted.

## Why

Debugging the terminal widget produced half a dozen throwaway probe scripts,
each the same three lines: open a session, poke it, print what came back. Every
one of them was written because `rtt-tui.js` is a single monolithic mode — it
can only ever launch the full two-pane UI, so any question that is *not* "show
me the shell" needs its own script.

The four questions that actually recur:

1. **Is anything attached, and is the claim free?** (`libjlinkarm.so` found?
   which version? does `open()` succeed, or is openocd holding the probe?)
2. **What is on the wire, byte for byte?** — the question that separates
   "the device truncates" from "the emulator eats it". Needs a RAW
   `dataReceived` capture with no VT parser anywhere in the path. This is
   exactly what was missing when the `ft_pb_dump` fragment loss was found:
   the capture had to be hand-written.
3. **What does the device answer to one command?** — send `kernel version`,
   print the reply, exit. Scriptable, greppable, no terminal needed.
4. **Give me the interactive shell.** — today's `rtt-tui.js`.

`lib/cli.js` already supplies everything a multi-verb tool needs — a command
tree, `?`/Tab, `print`/`set`, and an `export`/`import` round-trip that doubles
as a saved connection profile. The work is the verbs, not the CLI.

## Shape: one binary-ish script, two front-ends

```
qorejs examples/rtt-cli.js probe                    # one-shot: dispatch, print, exit
qorejs examples/rtt-cli.js tap channel=1 file=cap.bin
qorejs examples/rtt-cli.js exec cmd="kernel version"
qorejs examples/rtt-cli.js tui mode=split
qorejs examples/rtt-cli.js                          # no args -> cli.runTui modal shell
```

**argv is dispatched as ONE `cli.js` line** (`core.dispatch(argv.join(' '))`),
so the grammar a user types at the modal prompt is character-identical to the
grammar they type in a shell script. That is the whole reason to build this on
`lib/cli.js` rather than on a second `QCommandLineParser`.

The cost, stated plainly: **the options are `field=value`, not `--flag`.**
`rtt-tui.js --mode split --shell-rows 12` becomes `rtt-cli.js tui mode=split
shell-rows=12`. This is not GNU-conventional and will surprise. It is accepted
because the alternative — a GNU parser outside plus a `cli.js` grammar inside —
means two vocabularies for one tool, and the modal shell is where the discovery
affordances (`?`, Tab) live. Mitigation: `--help`/`-h` as the first argv token
is rewritten to `?`, and an unknown `--x` argument fails with a message naming
the `field=value` form.

Exit code: `dispatchOk(line).ok ? 0 : 1` for synchronous verbs; async verbs
carry their own (see below).

## The tree

```
/                  container  verbs: probe  tap  exec  tui  open  close
  session          singleton  connection settings (a plain JS config object)
  status           singleton  cli.qobject(rttSession) — LIVE state, read-mostly
  channel          resource   the channels opened so far (rung 3)
```

- **`/session`** holds what `open()` needs: `transport` (`jlink`|`tcp`),
  `host`, `shell-port`, `log-port`, `device`, `interface`, `speed`,
  `shell-channel`, `log-channel`, `library-path`, `line-ending`,
  `poll-interval`. A `cli.singleton` over a one-row array backend whose row IS
  the config object. Two ways to fill it, and both come free:
  - `set device=NRF52840_XXAA speed=4000` at the prompt, then `probe`;
  - **`export` > profile.rsc / `import file=profile.rsc`** — the saved
    connection profile, with no config-file format to invent.

  Defaults come from `$QOREJS_RTT_*` env vars (e.g. `QOREJS_RTT_DEVICE`), so a
  one-shot `rtt-cli probe` on a developer's own bench needs no arguments at all.

- **`/status`** is `cli.qobject(session)` over the live `JsRttSession`, whose
  `Q_PROPERTY`s (`transport`/`connected`/`errorString`/`libraryPath`/
  `lineEnding`/`pollInterval`/`description`) `repl.schemaOf` already reflects,
  with NOTIFY signals the qobject backend already wires. `print` shows the live
  state; a `subscribe` in a future view refreshes it. Deliberately separate from
  `/session`: **config the user typed** and **state the device reports** are
  different objects with different lifetimes, and merging them makes `set
  connected=true` look meaningful.

- **`/channel`** (rung 3) — one row per `session.channel(up, down)` created so
  far: `name`, `up`, `down`, `rx` (bytes seen), `tx`. `add name=log up=1`
  creates one; `remove` is refused (channels outlive open/close by design).
  Earns its place only once more than two channels are in play; not MVP.

**Every root verb also accepts trailing `field=value` overrides** merged onto
the `/session` config for that one command (`probe device=NRF52840_XXAA`), so a
one-shot invocation never needs two dispatches. `cli.js` already hands a custom
verb an unparsed `opts.args` plus a `field=value` bag in `opts.params`.

## The verbs

### `probe`

Answers question 1 and touches nothing else. Sequence: report
`jlinkAvailable()`, `jlinkLibraryPath()`, `jlinkVersion()` (all three work with
no probe attached and never throw); then `open()` the configured transport,
wait for `opened` / `error` / a 3 s timeout, print `description`, `connected`,
`errorString`; `close()`. Exit 0 iff connected.

The output is deliberately a `print`-style key/value table, not prose, so
`rtt-cli probe | grep connected` works.

### `tap [channel=N] [file=<path>] [seconds=N] [text=true]`

Question 2, and the reason this plan exists. Opens the session, subscribes to
**`dataReceived`** — the raw-as-read signal, NOT `textReceived` — and writes
each buffer verbatim to `file=` (a `QFile`) or to stdout. **No VT parser, no
UTF-8 reassembly, no ANSI stripping, no line buffering** anywhere in the path;
that is the entire value of the verb. `text=true` opts into `textReceived`
instead (the channel's UTF-8 reassembly) for the common "just let me read it"
case.

Ends on Ctrl-C, on `seconds=N`, or on the session's fatal `error`. Prints a
byte count to stderr on the way out so stdout stays pure capture.

### `exec cmd="<text>" [channel=N] [timeout=2000] [gap=300]`

Question 3. `writeLine(cmd)` on the shell channel, accumulate `textReceived`,
finish on a `gap` ms lull in traffic or at `timeout`, print what arrived, exit.

Two device facts from `plans/done/022-rtt-terminal.md` shape it: **the device echoes
what it receives**, so the first echoed line is dropped from the output by
default (`echo=true` keeps it); and **Zephyr's output is ANSI-coloured**, so the
default strips SGR/cursor sequences for a clean grep, with `raw=true` to keep
them. Note this is the ONE place stripping is right — `tap` never strips.

### `tui [mode=split|mix|both] [shell-rows=N] [scrollback=N]`

Instantiates `examples/rtt-tui.qml` with the same properties
`rtt-tui.js` passes. `examples/rtt-tui.js` is then **deleted**, and
`tests/tui/test-rtt-tui.sh` re-pointed at `rtt-cli.js tui mode=<m>`.

**Was a known limitation, now BUILT (2026-08-05):** `tui` from *inside* the
modal shell used to be REFUSED — `cli.runTui` holds an `InlineRegion` on the
controlling terminal and `rtt-tui.qml` is a second one, which the
one-controlling-terminal guard (`tui-screen-base.cpp`) rejects, correctly. The
fix is `plans/done/019-tui-from-repl.md`'s mechanism (`InlineRegion.fullscreen` + a
`done(result)` modal contract) minus the C++: `lib/cli.js` gained
`core.openModal(url, props) -> Promise` + `setModalHandler(fn)`, and
`lib/cli-tui.qml` implements the handler — it parks the request on a
zero-interval `Timer` (a verb runs synchronously *inside* `dispatch`, so the
tree may only be touched once that unwound), swaps its prompt for the document,
and settles the promise from `done`. A host that registers no handler (the
one-shot CLI, cooked-mode) rejects, so a verb has one code path. The open/close
mechanics live in **`lib/modal-host.js`**, shared with `repl-tui.qml`'s
`tui.open()` (embedded beside it in qrc) — one modal host instead of two
near-verbatim copies that had already drifted; the REPL gained the
`interceptCtrlC`/`hostKeyPressed` members on the way.

Two consequences the RTT side had to absorb:

- **The document cannot be `rtt-tui.qml`** — that IS the second `InlineRegion`.
  The pane was split out as `examples/RttShell.qml` (a plain `Vbox`: status bar +
  `Terminal`, `signal done`, and a `logSink` for wherever the log stream goes).
  `rtt-tui.qml` is now just the standalone `InlineRegion` host around it, passing
  itself as the `logSink`. CapitalCase because QML resolves it as a *type*.
- **`mode=split` and `mode=both` cannot survive the swap.** While the region is
  fullscreen there is no scrollback above it (`log()` buffers to a capped ring
  and replays on close), so both degrade to `mix` with the reason in the verb's
  output — `both`'s scrollback half would otherwise be dropped quietly while
  the status bar still said "both".

Modal contract additions the front-end honours (all optional, all used by
`RttShell`): `property bool interceptCtrlC` (applied to the region while the
modal is up, restored after — Ctrl-C must reach the *device* shell) and
`function hostKeyPressed(key, text)` (the region owns the tty and decodes bytes
to key events, so a modal that wants Ctrl-D gets it forwarded after item
dispatch). Ctrl-C otherwise cancels the modal — or, in the one-loop-turn window
before the parked request opens, cancels the *request* — never the CLI session.
Two obligations the modal itself carries: connect-long-lived-senders then
**disconnect in `Component.onDestruction`** (the session and its channels
deliberately outlive the modal, and Qt does not drop a `.connect(fn)` closure
when the document that captured it dies — a stale handler fires a TypeError per
device line, stacking with each open), and never hold the only copy of a
link-lost message in a dropped `logSink` (`RttShell.emitLog` falls back to the
pane when there is no sink).

Tests: `tests/tui/test-rtt-cli-modal.sh` + `rtt-modal-check.js` (headless
`QOREJS_TTY=buffer`, fake `rtt server` pipes from the shared
`tests/tui/rtt-fake.js` fixture: typed line → fullscreen swap → pane renders the
device's ANSI → keys reach the device → Ctrl-D restores a working prompt →
post-close device traffic dispatches nothing (stale handlers print TypeError;
the wrapper greps) → a Ctrl-C batched with the `tui` line cancels the pending
request without killing the session), the modal branch of
`tests/test-rtt-cli.js` (a fake handler stands in for the front-end — no
terminal needed), and `tests/test-cli.js` for the core API.

### `open` / `close`

Explicit session lifecycle for the modal shell, where `probe`'s
open-report-close is the wrong granularity: `open`, then several `exec`s
against one live session, then `close`. In one-shot mode they are near-useless
(the process exits) and exist only for symmetry.

## Async verbs in a synchronous framework

`cli.js` verbs are `run(node, opts, session) -> envelope`, called synchronously
from `dispatch`. `tap`/`exec`/`probe` are not synchronous. The seam:

- The script owns a tiny **host object** with two members: `out(text)` (a
  streaming sink) and `finish(code)`.
- A verb returns *immediately* with a short status envelope ("capturing on
  channel 1, Ctrl-C to stop") and does its real work from signal handlers,
  writing through `host.out`.
- **One-shot host:** `out` is `console.log`; `finish(code)` calls `exit(code)`.
  After `dispatch` returns, the host exits at once UNLESS the verb called
  `host.hold()` — a pending-count the async verbs take and release. The
  event-loop pin is the existing `setInterval(function(){}, 0x7fffffff)` idiom
  (quirk #5).
- **Modal-shell host:** `out` is the `InlineRegion`'s `root.log()`
  (`lib/cli-tui.qml` already logs every dispatch line through it), so a running
  `tap` streams into the transcript above a live prompt with no new machinery.
  `finish` is a no-op there.

This keeps every async decision in the example and asks nothing of `lib/cli.js`
beyond what it already does.

## Framework changes to `lib/cli.js` (small, and generally useful)

1. **Custom verbs on container nodes.** `execCustomVerb` and `verbsFor` are
   already kind-agnostic; only `buildNode` refuses to carry `customVerbs` on a
   container. Add a `cli.container({ children: {...}, verbs: [...] })` marker
   constructor (a bare object stays a plain container, unchanged) and one branch
   in `buildNode`. Without it the root can only be a `singleton`, which forfeits
   `/session` and `/status` as sub-nodes.
2. **Help text for a custom verb.** `cli.verb(name, run, params)` gains an
   optional `help` string (or a 4th argument), surfaced by `helpText` so
   `probe ?` explains itself instead of answering `no help for 'probe'`.
3. *(Not planned, noted)* arg-position completion after a custom verb — Tab
   after `probe ` offers nothing today. Deferred with the CRUD verbs' own
   arg completion.

Both changes are additive and covered by the existing `tests/test-cli.js`
surface; neither touches the grammar.

## Rungs

1. **Tree + `probe` + `exec`, one-shot only.** Includes the two `cli.js`
   extensions and the `/session`+`/status` nodes. Testable with no hardware
   against `tests/rtt-fake-server.js`.
2. **`tap`** (raw capture, file + stdout, `seconds=`), and the modal shell
   (`cli.runTui` when argv is empty) with streaming into the transcript.
3. **`tui` verb**; delete `examples/rtt-tui.js`; re-point
   `tests/tui/test-rtt-tui.sh`. `/channel` resource if it has earned itself by
   then.

## Tests

- **`tests/test-rtt-cli.js`** — no hardware: build the tree in-process, assert
  `?` lists the verbs, `probe` against a deliberately absent library reports
  not-connected and exit-1 semantics, `probe`/`exec` against
  `tests/rtt-fake-server.js` (the existing out-of-process fake openocd used by
  `test-rtt-tcp.js`) round-trip, `/session set` + `export`/`import` round-trip
  reproduces the config.
- **`tests/test-rtt-cli-tap.sh`** — `tap` writes byte-exact capture: feed a
  known byte sequence including a mid-UTF-8 split and an ANSI run through the
  fake server, assert the captured file is identical to what was sent (the
  claim `tap` exists to make). Shell, because it needs a second process and a
  file compare.
- **`tests/test-cli.js`** — extended for container verbs + verb help.
- **`tests/tui/test-rtt-tui.sh`** — re-pointed at the `tui` verb, assertions
  unchanged.

## Docs

`docs/qorejs/09-cli-args.md` is about `QCommandLineParser` and is NOT the right
home. The hierarchical CLI has no user-facing doc yet (`plans/018-hierarchical-cli.md`
is the design note); the `rtt` tool is a good excuse to write one — but that is
a separate deliverable. Minimum here: the header comment in
`examples/rtt-cli.js` carries the usage block, and `examples/README.md` gains
the entry that `rtt-tui.js` vacates.

## Open questions

1. **Should this ship as an example or as an installed tool?** It is written as
   `examples/rtt-cli.js` with a `#!/usr/bin/env qorejs` shebang, but a user
   wants `rtt probe` on `$PATH`, not a path into a source checkout. Nothing
   installs `examples/`. Deferred — the same question `lib/*.js` had before the
   qrc embedding, and the answer will probably be the same shape.
2. **Does `exec` need a `--wait-for=<regex>` instead of an idle gap?** A gap is
   guesswork on a chatty device. A prompt-match terminator is more correct but
   needs the caller to know the prompt string. Start with the gap; add
   `until=<regex>` if it proves flaky.
3. **`tap` on multiple channels at once** (interleaved, tagged) — a real need
   when correlating log and shell timing, but the tagging destroys the
   byte-exactness that is `tap`'s whole point. Probably a separate verb
   (`watch`) rather than a `tap` flag.
