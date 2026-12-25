# TUI terminal abstraction — decoupling Screen from fd 0/1

> **Status: Slices A, A.1, A.2, B, §5.2, §5 LANDED.** The `TuiAnsiTty` interface + three
> impls are in (`lib/tui/terminal/ansi-tty.h`, `local-ansi-tty.{h,cpp}`,
> `headless-ansi-tty.h`, `buffer-ansi-tty.h`); `TuiScreenBase` ctor picks
> `LocalTtyAnsiTty` (interactive) or `HeadlessTty` (piped/non-tty) on
> `isatty(stdout)`, or `BufferAnsiTty` (test double) under `QOREJS_TTY=buffer`,
> and `Screen`/`InlineRegion` route all fd/signal I/O through `m_tty`.
> `BufferAnsiTty` (A.2) is the §2.1 in-process test double: captures writes,
> scripts `sendInput`/`sendResize` (emit `dataReceived`/`sizeChanged`), and
> `isInteractive()==true` so `initTerminal` runs the full input pipeline — letting
> a QML fixture or JS driver pilot a TUI headless via `Q_INVOKABLE`
> `ttySendInput`/`ttyResize`/`ttyCapturedOutput` forwarders on Screen, no PTY.
> **Slice B (the `TuiTerminal` cell layer) LANDED:** `lib/tui/terminal/tui-terminal.{h,cpp}`
> owns the tty + front/back `CellBuffer`s + `ColorTier` + `KeyParser` + escape
> timer + lastOutput/everRendered/diff/force. `TuiScreenBase` holds a `TuiTerminal*`
> (built in the ctor); it parses bytes→`keyEvent`/`mouseEvent`/`interrupted`
> signals (Ctrl-C stops the mouse drain) and renders cells→ANSI via `present()`.
> `doRender` collapsed to paint→`present()` in both `Screen`/`InlineRegion`;
> `paintTree`/`paintOverlays` take explicit `CellBuffer&`+`ColorTier`; cursor info
> flows through a `TuiCursorInfo` struct (`cursorInfoForFocused()`), decoupling
> Terminal from `TuiItem`. `present()`'s force rule — `!everRendered || forceFull
> || back.size≠front.size` — is proven equivalent to both old `doRender` emit
> blocks (first-frame, cols/rows change, Inline region-clamp/buffer-resize all
> surface as a back/front size mismatch). **§5.2 LANDED:** `log()` keeps its
> scrollback pre-amble, then sets `m_forceFull` + calls `present()` for the
> post-scroll redraw — one flag unifies first-frame/resize/log. Visually-identical,
> not byte-identical (+a redundant leading `CUP+ED`; one fewer trailing SGR reset);
> the substring byte-pin test stays green. **§5 LANDED:** the two ~90% copy-paste
> `doRender` bodies collapsed into one concrete `TuiScreenBase::doRender()`;
> placement variation is `overlaysSupported()` (gates `paintOverlays`) + a new
> `prepareRegion(termRows)` virtual (inline clamp). `resized()` fires on the
> back/region dimension mismatch — equivalent to both old per-placement
> `sizeChanged` rules. Behavior-identical, tests green.
> **§6 (registry) LANDED (partial).** `s_active` (single pointer) split into a
> `QSet<TuiScreenBase*> s_screens` registry + a dedicated `s_consoleScreen`
> target; its three overloaded jobs are decoupled — the one-per-process guard
> relaxed to **one-controlling-terminal-per-process** (new
> `TuiAnsiTty::ownsControllingTerminal()`, true only for `LocalTtyAnsiTty`; so
> StreamTty/Buffer/Headless screens multiply — N on one event loop), init-success
> read per-instance via `m_initDone` (subclasses stopped reading `s_active`), and
> console redirect routes to `s_consoleScreen` — installed **only** by the local
> controlling-terminal InlineRegion (remote screens never seize the process
> handler). The `ttyDevice`→StreamTty swap moved above the guards so they see the
> real tty type. Covered by `tests/tui/test-tui-multi-screen.sh` (two headless
> Buffer screens coexist, independent input/render) +
> `test-tui-multi-screen-reject.sh` (pty: second controlling-terminal Screen still
> rejected). Deferred: **worker-guard dissolution** (kept — single event loop is
> main-thread so it never fires; thread-per-connection is §7.3's fallback) and the
> **console→Log fold** (§7.2, superseded by qml-logging).
> **§7.4 LANDED** (host plumbing): qorejs `--serve <app.qml> [host:port]` (default
> `0.0.0.0:4242`) + `--remote-ui <host:port>` are first-class binary modes. Strategy:
> embed the working example docs as qrc (mirroring `repl-tui.qml`) — `serve-host.js`
> (generalized `examples/remote-screen.js`, loopback-client half dropped) +
> `remote-client.qml` (from `examples/tui/remote-screen-client.qml`), loaded by thin
> `runServe`/`runRemoteUi` in `app/qorejs/remote-mode.cpp` (each ≈ `runReplTui`:
> load qrc doc, `disableAutoQuit`, return -1). Network stays in the dlopen'd
> `Qore.Network` plugin (`require('qore:network')` / `import Qore.Network`) — the
> host still links only Core+Qml (Qml itself transitively NEEDs QtNetwork, but no
> qorejs target does). Covered by `tests/tui/test-serve-remote-ui.sh` (serve+'q'/done
> via a scripted peer), `test-serve-drop.sh` (disconnect teardown, host resumes),
> `test-remote-ui-loopback.sh` (full `--serve`↔`--remote-ui` PTY round-trip), and
> `test-remote-args.sh` (arg/dispatch validation). Demo:
> `examples/tui/remote-dashboard.qml` (dual-mode served/local device dashboard);
> docs at `docs/tui/14-remote.md` (incl. the no-auth/no-TLS security note).
> Remaining: §5 deferred sub-parts (regionHeight/clearOnExit →
> `TuiTerminalConfig`, and the regionHeight grow path — no dedup gain;
> `overlaysSupported()` → terminal capability LANDED with the placement flip).
> **§7.3 LANDED (main-thread multi-engine).** The threading question resolved in
> favour of the single-loop shape: a new JS-facing `Session`
> (`lib/qore-runtime/session.{h,cpp}`, registered beside `Worker` in
> `runtime-setup.cpp`) builds an isolated `QQmlEngine` per connection over the
> host's ONE `EventTracker` (quirk #22) via `installRuntimeOn`, with
> `installExitGlobal`/`installPosixSignals` off so a session cannot kill the host.
> `--serve` now creates one session per client (a `QQmlComponent` is engine-bound,
> so each session compiles the document itself; the startup fail-fast became
> `Session.compile`). Thread-per-connection stays deferred — it is the same
> question `plans/020-wui.md` §9.6a parks, and the documented cost of the main-thread
> shape is that one session's SYNCHRONOUS work stalls the others.
> Three seam rules the implementation is built on: **no `QJSValue` crosses
> engines** (every `Session` accessor converts through `QVariant`; `Repl` returns
> `QJSValue`, so sessions forward `evaluate`/`complete`/… rather than exposing
> their `Repl`), a document's signals reach the host through a generic
> `on(name, cb)` relay (a moc-less `qt_metacall` override — the host never holds
> a pointer into the session's object graph), and `destroy()` defers teardown one
> loop turn because it is normally called from inside a relay callback.
> Sessions also made the Ctrl-C rule explicit: `TuiScreenBase` only exits the
> process on `interrupted` when its tty `ownsControllingTerminal()` — a remote
> client's Ctrl-C tears down its own session, not the server.
> Covered by `tests/test-session.js`, `tests/test-session-cap.sh`,
> `tests/tui/test-serve-multiclient.sh`.
> **§7.1 LANDED** (the client handshake): `StreamTty` parses a length-prefixed
> control protocol (0x01 keys / 0x02 resize / 0x03 handshake-JSON) off `readyRead`,
> the handshake sets size + colorTier + `ready()` and writes `kEnterAlt` (the enter
> fires at handshake, not `start()`, because the socket is unconnected at
> componentComplete in the loopback topology); `TuiAnsiTty::ready()` (default true)
> gates `TuiScreenBase::doRender()` so no stale 80x24 frame paints first — first
> frame renders on the handshake's `sizeChanged`; `colorTierChanged()` refreshes
> the cached tier. The `setSize` same-value short-circuit is bypassed in the
> handshake (direct `m_size=` + unconditional emit) so an exactly-80x24 client
> still wakes. Covered by `tests/tui/test-tui-streamtty{,-restore,-closed,-resize}.sh`.
> Peer is qorejs-speaking; raw-terminal/NAWS bridging stays the tui-remote
> WebSocket rung.
>
> **§5.3 + SocketAnsiTty LANDED (as `StreamTty`).** The restore-seq seam is in:
> `restore-sequences.h` (shared enter/restore/mouse constants + `tui::restoreSequence`
> builder), `TuiAnsiTty::setRestoreSequence` (no-op default), `TuiTerminal` tracks
> mouse state (`noteMouseTracking`) + pushes restore bytes on `start()`/toggle;
> `raw-mode.cpp` sources the shared constants (byte-identical, local signal path
> unchanged). `StreamTty` (`lib/tui/terminal/stream-ansi-tty.h`, header-only) wraps
> an open **`QIODevice`** (QtCore — so the Tui module stays QtNetwork-API-free; the
> `QTcpSocket` is owned by the host). A host injects it via the Screen's new
> `ttyDevice` Q_PROPERTY: the ctor's stand-in tty is swapped in `initTerminal`
> (`TuiTerminal::replaceTty`) before the isInteractive guard, mouse SGR re-emitted
> if enabled pre-swap, and `closed()` relayed (tty→terminal→screen). Covered by
> `tests/tui/test-tui-streamtty.sh` (loopback: Screen renders ANSI to a TcpServer,
> reads it back, keystroke round-trips). **Note:** `SocketAnsiTty` was renamed
> `StreamTty` because it wraps a `QIODevice`, not a `QTcpSocket` — the QIODevice cut
> is what keeps Tui QtNetwork-free (Network is only a transitive runtime dep via
> Qt6Qml). `TuiScreenBase::injectTty` static seam also added (lower-level,
> embedder-that-links-Tui path; the `ttyDevice` property is the qorejs/QML path).
> The design/seams below are still accurate; the two gotchas below cost real time
> and must hold for any follow-on slice.
>
> **§5.3 exit-restore delivery (follow-up fix).** The restore seq only leaves via
> `TuiAnsiTty::stop()`, whose sole graceful caller was `~TuiTerminal` — but the
> engine + Screen are leaked at process exit (`~TuiTerminal` never runs), so a
> `StreamTty` client was stranded in alt-screen/hidden-cursor after a normal
> `exit()`. Fixed by wiring `QCoreApplication::aboutToQuit → TuiTerminal::stop()`
> in `initTerminal` for any tty whose new `selfRestoresOnExit()` is false;
> `LocalTty` returns true (its byte-pinned atexit/signal path stays authoritative
> and untouched). `StreamTty::stop()` blocks on `waitForBytesWritten` because it
> runs as the loop unwinds — otherwise the bytes die in the socket buffer.
> Covered by `tests/tui/test-tui-streamtty-restore.sh` (two-process: a collector
> "client terminal" asserts it receives the restore markers after the host's
> normal exit). Example: `examples/remote-screen.js` serves a Screen over a
> loopback socket via `ttyDevice`.
>
> **§7.1 closed this gap:** `StreamTty` now sends the alt-screen ENTER (`?1049h`)
> at handshake time (the device is provably connected then — `start()` runs at
> componentComplete when the loopback socket may still be unconnected) and renders
> at the client-advertised size, not a fixed 80×24. See §4 (LANDED).

## Slice A gotchas (discovered in implementation)

1. **`m_tty` must be constructed in the `TuiScreenBase` ctor, not `initTerminal`.**
   `setMouseMode` is a `Q_PROPERTY` setter fired by QML bindings *before*
   `componentComplete`/`initTerminal` — so a tty constructed in `initTerminal`
   is null at first `setMouseMode` → SIGSEGV across every mouse/dialog test.
   `LocalTtyAnsiTty`'s ctor touches no globals, so constructing it in the base
   ctor is safe and the worker-thread guard in `initTerminal` still gates all
   the real fd/signal setup (which lives in `start()`). `altScreen` is therefore
   a `setAltScreen()` setter (called from `initTerminal`, which knows it), not a
   ctor param.

2. **`doRender()` has no `s_active`/`isatty` guard — headless renders still run.**
   When `initTerminal` bails on `!isatty` (piped/file stdout), child reactivity
   still calls `scheduleRender`→`doRender`, which renders into `m_buffer` and
   writes a frame to fd 1 at a default 80×24. **Slice A.1 (HeadlessTty) retired
   the LocalTtyAnsiTty constraint this used to impose:** the ctor now routes the
   piped path to `HeadlessTty` (fixed 80×24, fd-1 pass-through, no
   raw/signal/stdin), so `LocalTtyAnsiTty` is interactive-only and the
   "never-cache size / unconditional write" wording no longer constrains it.
   Two reader shapes both stay green: (a) the layout tests
   (`test-tui-fill-share*.sh`, `test-tui-measure-clamp.sh`) assert in-process via
   `TuiScreenBase::inspect()` / `lastOutputString()` and print an `*_OK` marker
   to fd 2; (b) `test-tui-qoreml.sh` greps a rendered label straight off stdout
   (after ANSI-stripping) — which is why `HeadlessTty::write()` passes through to
   fd 1 rather than discarding. `BufferAnsiTty` (scripted input + captured
   output) LANDED later as slice A.2 (see the status header).

---


The complement to `plans/009-tui-remote.md`. That doc designs the *Device/state*
seam (state remote, UI local). This designs the **rendering seam**: detaching
`Screen` from the hardcoded controlling terminal so one process can drive many
terminals — e.g. a `Screen` (a QML document) per incoming TCP connection.

## 1. Problem statement

`TuiScreenBase` is welded to *the one controlling TTY*. Every I/O path hardcodes
`STDOUT_FILENO`/`STDIN_FILENO`, and a pile of process-global state enforces
"one Screen per process":

| Resource | Where (approx) | Nature |
|---|---|---|
| `s_active` singleton | `tui-screen-base.cpp` | one Screen/process |
| write rendered frame | `::write(STDOUT_FILENO,…)` `tui-screen.cpp` | in-band bytes |
| input | `QSocketNotifier(STDIN_FILENO)` → `::read` → `KeyParser` | in-band bytes |
| raw mode | `RawMode`/termios | **OOB, fd-local** |
| initial size | `ioctl(TIOCGWINSZ)` | **OOB** |
| resize | `SIGWINCH` + self-pipe | **OOB** |
| color caps | `detectColorTier()` (env) | **OOB** |
| "interactive?" | `isatty(STDOUT_FILENO)` | **OOB** |
| console redirect | `qInstallMessageHandler` → `s_active->log` | process-global |

That same global state is what forces the *"Tui: cannot be constructed on a
worker thread"* guard (`tui-screen-base.cpp` `initTerminal`): the guard exists
because `initTerminal` touches SIGWINCH + the controlling TTY. De-globalize the
I/O and the guard dissolves with it.

**Key observation:** almost everything written *out* is already in-band ANSI
(frame, alt-screen enter, cursor hide, mouse SGR). Those just need routing
through a `write()` instead of fd 1, and they flow to a socket client unchanged.
The *only* genuinely out-of-band, fd-specific things are **termios raw-mode**,
**size + size-change**, and **capability detection**. That small OOB set is the
entire abstraction surface.

## 2. Two-layer abstraction

Each layer models *something* (an endpoint, a display), not a dumb pipe.

```
   Screen ──cells──▶ TuiTerminal ──ANSI──▶ TuiAnsiTty ──bytes──▶ wire / TTY
          ◀─events──            ◀─bytes──
```

### 2.1 `TuiAnsiTty` (low) — the terminal on the other side

An endpoint that eats ANSI and emits keystrokes. Knows nothing about cells,
key parsing, or rendering.

```cpp
class TuiAnsiTty : public QObject {
    Q_OBJECT
public:
    virtual bool write(const QByteArray& ansi) = 0;   // queue ANSI toward the terminal
    virtual QSize size() const = 0;
    virtual tui::ColorTier colorTier() const = 0;
    virtual bool isInteractive() const = 0;
    virtual void setRawMode(bool on) = 0;             // termios (local) / no-op (socket)
    virtual void setRestoreSequence(const QByteArray& seq) = 0;  // crash-safe teardown — §5.3
    virtual void start() = 0;
    virtual void stop()  = 0;
signals:
    void dataReceived(const QByteArray& bytes);       // raw keystrokes
    void sizeChanged(QSize);
    void closed();
};
```

Implementations:
- **`LocalTtyAnsiTty`** — fds 0/1, `QSocketNotifier` on stdin, `ioctl(TIOCGWINSZ)`,
  `SIGWINCH` self-pipe, `detectColorTier()`, `isatty()`, owns `RawMode`/termios.
  **ALL the process-global mess lives here and only here**, and it is naturally
  a singleton (one controlling TTY).
- **`SocketAnsiTty`** — wraps `QTcpSocket`. `write()` → `socket->write()` (Qt
  buffers + drains → free backpressure). `dataReceived` from `readyRead`.
  size/caps from an in-band handshake (§4). `setRawMode` no-op (client owns its
  termios). `closed` from `disconnected`. **No statics, no termios, no signals →
  N instances coexist on one event loop.**
- **`BufferAnsiTty`** (LANDED, A.2) — scripted input, captured output, fixed
  `size()`. The in-process test double: `isInteractive()==true` so
  `initTerminal` runs the full pipeline, `start()`/`setRawMode` no-op; selected
  by `QOREJS_TTY=buffer`. Driven via Screen's `Q_INVOKABLE`
  `ttySendInput`/`ttyResize`/`ttyCapturedOutput` forwarders (the interface's
  default-no-op `sendInput`/`sendResize`/`capturedOutput`). Makes Screen
  unit-testable headless without a PTY.

### 2.2 `TuiTerminal` (high) — the cell display we drive

A cell grid you paint into and `present()`. Owns the cell↔ANSI translation.

```cpp
class TuiTerminal : public QObject {
    Q_OBJECT
public:
    explicit TuiTerminal(TuiAnsiTty* tty, const TuiTerminalConfig& cfg);

    QSize size() const;                  // the cell grid (region) — cols x H
    tui::CellBuffer& buffer();           // back buffer, sized to size() — paint into this
    void present(const TuiCursorInfo& cursor);   // diff vs front, emit ANSI, write, swap
    void setDiffEnabled(bool);
    void setMouseTracking(bool);         // emits SGR enable/disable through tty (+restore)
    QByteArray lastOutput() const;
    void log(const QString& text);       // scrollback log — inline config only (§5.2)

signals:
    void keyEvent(const tui::KeyEvent&);
    void mouseEvent(const tui::MouseEvent&);
    void resized(QSize);
    void closed();
};
```

Owns: front/back `CellBuffer`s, `ColorTier` (from the tty), `KeyParser` + escape
timer (feeds on `tty.dataReceived`, emits `keyEvent`/`mouseEvent`),
`emitDiff`/`emitFull`, cursor-sequence (CUP+DECSCUSR) emission, and the
`forceFull` flag (§5.2).

## 3. What Screen becomes

`TuiScreenBase` drops `m_rawMode`, `m_stdinNotifier`, `m_sigwinchNotifier`, the
SIGWINCH statics, `m_buffer`/`m_frontBuffer`, `m_tier`, `KeyParser`, and every
`STDOUT_FILENO`/`STDIN_FILENO`. It gains a `TuiTerminal*` (injected). It keeps
the **scene graph**: item tree, Yoga layout, focus, overlays, mouse/key
**dispatch**, `paintTree`/`paintOverlays`.

`doRender()` collapses to:

```cpp
paintTree(m_terminal->buffer());     // paintTree/paintOverlays take a CellBuffer&
paintOverlays();
m_terminal->present(cursorInfoForFocusedItem());
```

`columns()`/`rows()` forward `m_terminal->size()`; `resized`/`scheduleRender`
hang off `m_terminal->resized`; `keyEvent`/`mouseEvent`/`closed` wire to dispatch
/ `interrupted`.

Consequences:
- **The worker-thread guard disappears.** Only `LocalTtyAnsiTty` keeps
  thread/singleton constraints; `Screen` is thread-neutral.
- **`s_active` singleton → registry** (`QSet<TuiScreenBase*>`), needed only for
  the remaining process-global (console redirect — §6).

## 4. SocketAnsiTty handshake (LANDED — §7.1)

> **Implemented in `StreamTty` (`lib/tui/terminal/stream-ansi-tty.h`).** The wire
> format is a length-prefixed control frame `[type:u8][len:u32 BE][payload]`:
> `0x01` keys (raw bytes → `dataReceived`), `0x02` resize (JSON `{cols,rows}` →
> `setSize`), `0x03` handshake (JSON `{cols,rows,tier[,term]}` → size + tier +
> `ready()` + write `kEnterAlt` + emit `sizeChanged`). `TuiAnsiTty::ready()`
> (default true) gates `TuiScreenBase::doRender()`, so the first frame waits for
> the handshake; `colorTierChanged()` refreshes the cached tier + forces a full
> re-emit. The enter fires at handshake (not `start()`), because the socket is
> unconnected at componentComplete in the loopback topology. The handshake sets
> `m_size` directly + emits unconditionally — the public `setSize`'s same-value
> short-circuit would wedge an exactly-80×24 client. Unknown type / oversize /
> truncated trailing frame → `closed()` (no resync; the peer is qorejs-speaking).
> Covered by `tests/tui/test-tui-streamtty{,-restore,-closed,-resize}.sh`. The
> contract below is the design; raw-terminal/NAWS bridging stays the tui-remote
> WebSocket rung 4/5.

A local TTY answers `size()`/`colorTier()` synchronously (`ioctl`, env). A socket
**cannot** — those arrive after connect. So the contract is: **`start()` does not
imply ready; the first frame renders on the first `sizeChanged`.** For
`LocalTtyAnsiTty`, `start()` emits `sizeChanged` synchronously → behavior
unchanged. For sockets, the first frame waits for the handshake frame
(client advertises cols/rows + TERM/colors; resize arrives in-band as NAWS /
SSH window-change / a custom frame). Aligns with the existing `m_everRendered`
first-frame logic.

## 5. Screen / InlineRegion unify into TuiTerminal config

> **CORE LANDED:** the two `doRender` bodies collapsed into one concrete
> `TuiScreenBase::doRender()` (`lib/tui/tui-screen-base.cpp`); placement hooks are
> `overlaysSupported()` (gates `paintOverlays`, fullscreen only) and a new
> `prepareRegion(termRows)` virtual (inline `regionHeight` clamp + `setRegionHeight`).
> `resized()` fires on the back/region dimension mismatch, equivalent to both old
> `sizeChanged` rules. The subclasses dropped their `doRender` overrides.
> **RUNTIME PLACEMENT FLIP LANDED (2026-07-28)** — the piece
> `plans/done/019-tui-from-repl.md` needed. `TuiTerminal::setPlacement()` switches
> Fullscreen↔InlineBottom on a live terminal: `setAltScreen` on the tty (so
> LocalTty's signal-safe `doRestore` stays correct mid-flip), the
> `kEnterAlt`/`kRestoreAlt` bytes, `pushRestore()`, `m_forceFull` for a full
> re-emit at the new `originRow()`, and a `termResized` so the Screen re-runs
> `prepareRegion` and re-sizes the back buffer. Exposed to QML as
> `InlineRegion.fullscreen` (a temporary takeover, not a new public enum;
> `Screen` is unaffected). `overlaysSupported()` **became a terminal
> capability** as designed (`TuiTerminal::supportsOverlays()`, mirrored by
> `supportsLog()`): it is no longer a `TuiScreenBase` virtual and no longer a
> subclass trait, so an InlineRegion that has taken the screen can float a
> `Popup` and refuses one again when the region returns. Consequences handled in
> `TuiInlineRegion`: `prepareRegion` and `emitExitSequence` no-op while
> fullscreen (region == terminal; the alt-screen restore IS the teardown), and
> `log()` has no scrollback to scroll into so lines are buffered (bounded) and
> replayed on the way back. Covered by `tests/tui/test-tui-placement.sh`.
> **Still deferred:** moving `regionHeight`/`clearOnExit` into
> `TuiTerminalConfig` (no dedup gain, churns a stable QML API), and the
> `regionHeight` GROW path — the region's newline allocation is one-shot at
> `componentComplete`, so raising `regionHeight` later still does not push more
> scrollback. A modal does not need it (the alt-screen leaves the normal buffer
> untouched), so it stayed unbuilt.

Today `TuiScreen::doRender` and `TuiInlineRegion::doRender` are ~90% copy-paste.
Every delta is a *terminal-presentation* concern; NONE is scene-graph:

| | Fullscreen | Inline |
|---|---|---|
| buffer / layout height | full `rows` | `regionHeight` |
| origin row (`startRow`) | `1` | `termRows - H + 1` (bottom) |
| alt-screen | yes | no |
| startup | — | emit `H` newlines (reserve + push prompt up) |
| teardown | leave alt-screen | cursor-below / clear (`clearOnExit`) |
| `log()` scrollback | — | yes |
| overlays | yes | no |

All of these are downstream of ONE bit: do you own the whole screen (alt-screen)
or a bottom slice of the normal buffer? **Fullscreen is the degenerate case;
Inline is the more general "region of height H at origin R".** So they become two
*configs* of one `TuiTerminal`, not two classes:

```cpp
struct TuiTerminalConfig {
    enum Placement { Fullscreen, InlineBottom };
    Placement placement   = Fullscreen;
    int       regionHeight = 0;       // InlineBottom; reactive (QML-bound)
    bool      clearOnExit  = false;
};
```

Derived (never stored twice — `size()` is the region, the full terminal rows
come from the tty):

```cpp
QSize TuiTerminal::size() const {
    QSize term = m_tty->size();
    return placement()==Fullscreen ? term
         : QSize(term.width(), qMin(m_regionHeight, term.height()-1));
}
int  originRow()          const;  // 1, or term.rows - size().height() + 1
bool altScreen()          const { return placement()==Fullscreen; }
bool supportsLog()        const { return !altScreen(); }  // scrollback exists
bool supportsOverlays()   const { return altScreen(); }   // room above
```

The QML elements `Screen`/`InlineRegion` stay as public API but become thin:
a shared scene-graph base + a configured `TuiTerminal`. `overlaysSupported()`
and `log()` stop being Screen virtuals — they are terminal capabilities.

### 5.2 `log()` reuses present() via forceFull  — LANDED

> Implemented in `TuiTerminal::log()` (`lib/tui/terminal/tui-terminal.cpp`).
> Divergence from the pseudo-code below: the impl **keeps the `\n`→`\r\n`
> substitution** in the pre-amble (raw-mode/OPOST-off staircase fix, commit
> `17b3617`) — the pseudo-code's `text.toUtf8()` would drop it and break both
> the staircase behavior and the `a\r\nb` byte-pin. It also passes a hidden
> `TuiCursorInfo{}` (no `m_lastCursor` member) to match the original always-hide
> tail. `present()` now also updates `m_front`/`m_lastOutput`/`m_everRendered`
> (safe and correct, since the region on glass once again matches `m_back`).

`log()` scrolls text into the real scrollback *above* the region, physically
disturbing the glass so the diff front-buffer is no longer valid. Instead of a
parallel `emitFull`, reuse the **same `forceFull` flag** that first-frame and
resize already need:

```cpp
void TuiTerminal::present(const TuiCursorInfo& cursor) {
    QByteArray out;
    if (m_diffEnabled && !m_forceFull) tui::emitDiff(m_front, m_back, m_tier, out, originRow());
    else                               tui::emitFull(m_back,           m_tier, out, originRow());
    appendCursorSequence(out, cursor, originRow());
    m_forceFull = false;
    m_lastOutput = out; m_lastCursor = cursor;
    m_tty->write(out);
    m_front = m_back;
}

void TuiTerminal::log(const QString& text) {       // supportsLog() only
    const int top = originRow();
    int extra = qMax(0, size().height() - (text.count('\n') + 1));
    QByteArray pre = "\x1b[" + QByteArray::number(top) + ";1H\x1b[J"
                   + text.toUtf8() + QByteArray(extra + 1, '\n');
    m_tty->write(pre);          // disturbs the glass
    m_forceFull = true;
    present(m_lastCursor);      // redraw region in place at originRow()
}
```

`forceFull` thus unifies the three "diff is stale" causes: first frame, resize,
`log()`.

### 5.3 Crash-safe restore belongs to the fd

Alt-screen/cursor/mouse-off are in-band ANSI, but their restore must run even on
SIGSEGV. So `TuiTerminal` *computes* its teardown bytes and hands them to the
tty via `setRestoreSequence()`; `LocalTtyAnsiTty` replays them from
atexit/signal handlers (+ termios restore); `SocketAnsiTty` just sends on stop
(a dropped connection self-resets at the client). `setMouseTracking(true)`
appends the disable pair to the registered restore too — closing the
"abnormal exit leaks mouse reporting" gap that `RawMode` guards today.

## 6. Console redirect / registry

> **Registry LANDED.** `s_active`→`s_screens` (QSet); guard relaxed to
> one-controlling-terminal-per-process via `TuiAnsiTty::ownsControllingTerminal()`;
> `m_initDone` replaced the init-success sentinel; console→`s_consoleScreen`
> (local screen only). The console→Log fold below stays open (§7.2).

`qInstallMessageHandler` is irreducibly process-global; today it routes
`console.log` → `s_active->log`. With N terminals, "whose stdout?" is ambiguous.
Decision needed: disable per-terminal console capture in the multi-terminal
server case, wiring it only for the single local terminal. **Superseded if the
`plans/done/010-qml-logging.md` framework lands** — there `console` is just a module and
the terminal scrollback is just a backend, so this stops being special.

## 7. Open questions

| # | Question | Notes |
|---|----------|-------|
| 7.1 | SocketAnsiTty handshake format | **LANDED.** Length-prefixed control protocol (keys/resize/handshake-JSON); `ready()` gates the first present; first frame on the handshake `sizeChanged`. Size + colorTier + alt-screen ENTER before first present. |
| 7.2 | Console redirect with N terminals | **RESOLVED.** Capture is installed only by the local controlling-terminal screen (`s_consoleScreen`, §6); remote screens never seize the process handler. The console→Log fold is superseded by `plans/done/010-qml-logging.md` (landed). |
| 7.3 | Threading model | **Single event loop LANDED** (`Session`, status record). Thread-per-connection deferred with `plans/020-wui.md` §9.6a — only if a screen starves others. |
| 7.4 | Where do `SocketAnsiTty`/server live? | **DECIDED + LANDED:** the tty impls live in `lib/tui/terminal/` (a `Screen` takes any `ttyDevice`); the server is qorejs host code (`--serve`, `serve-host.js`, network in the dlopen'd `Qore.Network`) — not the host-agnostic `Tui` module. |
| 7.5 | InlineRegion over a socket? | **LANDED (2026-10-09).** Works; one bug fixed on the way: the region allocation (`regionHeight` newlines) was written at `componentComplete`, before the socket connected, and was lost — the first frame painted over the peer's existing lines. Allocation now waits for the first ready frame (`TuiInlineRegion::allocateRegion`, from `prepareRegion` on a not-yet-ready tty). `tests/tui/test-tui-streamtty-inline.sh`. |
| 7.6 | Reconnect / resize race on connect | **RESOLVED by design + covered.** The first frame waits for the handshake (`ready()`), the handshake carries the size, and readers connect before the document loads (`plans/done/005-interactive-hosting.md`). A handshake + resize in ONE write settles on the resize — same test as 7.5. |

## 8. Key insights

1. **Two real abstractions, not a transport.** `TuiAnsiTty` = the terminal on the
   other side (ANSI in/out + OOB); `TuiTerminal` = the cell display we drive.
   Screen stops knowing ANSI exists.
2. **Out is already in-band; only termios/size/caps are OOB.** That tiny OOB set
   is the whole abstraction surface.
3. **All global mess confines to `LocalTtyAnsiTty`.** Which is fine — it is
   inherently a singleton. Sockets are stateless and multiply freely.
4. **The thread guard is a symptom, not a rule.** Remove the fd globals and
   Screen becomes thread-neutral; single-event-loop multi-screen falls out.
5. **Fullscreen is the degenerate InlineRegion.** Both are "region H at origin R";
   the Screen/InlineRegion class split collapses into `TuiTerminal` config.
6. **`forceFull` unifies first-frame / resize / log.** One flag, three stale-diff
   causes, no parallel emit path.
7. **Crash-safe restore lives at the fd, declared by the terminal.** In-band
   bytes, OOB durability — `setRestoreSequence()` bridges the two.

## 9. Related — the rendering-stack family

This doc is the rendering *enabler* that two other plans consume, each on a
different axis of "what drives the `Screen`." Its two halves are independent:

- **`009-tui-remote.md`** — the **spatial** axis (local↔remote). Consumes this
  doc's *transport* half: `SocketAnsiTty` (§2.1) *is* its rung-2 cell relay,
  and rung 4's scene-tree sync drives a `Screen` (§3) over a network. Its §2.2
  names the split explicitly — this doc is the *vertical/local* rendering
  ladder; remote is the *horizontal/wire* axis.
- **`done/019-tui-from-repl.md`** — the **temporal** axis (prompt↔modal, one process).
  Consumes only this doc's *placement* half: the Inline↔Fullscreen `Placement`
  flip (§5) is what makes a clean fullscreen modal, and §5.3 (crash-safe
  restore) covers modal teardown. It does **not** need the transport half.

So `tui-from-repl` ships without `SocketAnsiTty`; `tui-remote` ships without
the Placement work (InlineRegion "probably works" — its §10.15). The two
consumers compose — a REPL-launched modal can be a remote rung-5 view — and
`done/005-interactive-hosting.md` item **D** ("TUI over a transport") is the join of
them. The family diagram lives in `done/019-tui-from-repl.md`'s Related section.


## Status record (moved from CLAUDE.md, 2026-10-04)

Verbatim copy of the CLAUDE.md "Open topics" entry, moved here to keep
CLAUDE.md short. CLAUDE.md keeps a short summary + the rules that bind new code.

- **Terminal abstraction** — `plans/011-tui-terminal-abstraction.md`: decouple
  Screen from fd 0/1 via TuiAnsiTty (low) + TuiTerminal (high, cells
  interface). **Slices A, A.1, A.2, B, §5.2 LANDED** (`lib/tui/terminal/ansi-tty.h` +
  `local-ansi-tty.{h,cpp}` + header-only `headless-ansi-tty.h` +
  `buffer-ansi-tty.h`): `TuiAnsiTty` interface + three impls; the
  `TuiScreenBase` ctor picks `LocalTtyAnsiTty` (interactive) or `HeadlessTty`
  (piped/non-tty: fixed 80×24, fd-1 pass-through, no raw/signal/stdin) on
  `isatty(stdout)`, or `BufferAnsiTty` (test double: captures writes, scripts
  `sendInput`/`sendResize`, `isInteractive()==true` so the input pipeline runs)
  under `QOREJS_TTY=buffer`, and `Screen`/`InlineRegion` route all fd/signal I/O
  through `m_tty` (behavior-identical, tests green). `Screen` exposes
  `Q_INVOKABLE ttySendInput`/`ttyResize`/`ttyCapturedOutput` forwarders so a QML
  fixture or JS driver can pilot a TUI headless — no PTY. The headless split
  means `LocalTtyAnsiTty` is interactive-only. **Slice B (the `TuiTerminal`
  cell layer) LANDED:** owns the tty + front/back `CellBuffer`s + `ColorTier` +
  `KeyParser` + escape timer + diff/force; `TuiScreenBase` parses bytes→events
  and renders cells→ANSI via `present()`. **§5.2 LANDED:** `log()` routes its
  post-scroll redraw through `present()` via `m_forceFull` (visually-identical,
  not byte-identical) — one flag unifies first-frame/resize/log. **§5 LANDED:**
  the two ~90% copy-paste `doRender` bodies collapsed into one concrete
  `TuiScreenBase::doRender()`; placement hooks are `overlaysSupported()` (gates
  `paintOverlays`) + `prepareRegion(termRows)` (inline clamp); `resized()` fires
  on the back/region dimension mismatch. Behavior-identical, tests green. **§7.1
  LANDED (StreamTty client handshake):** `StreamTty` parses a length-prefixed
  control protocol off `readyRead` (`0x01` keys / `0x02` resize / `0x03`
  handshake-JSON `{cols,rows,tier}`); the handshake sets size + colorTier +
  `TuiAnsiTty::ready()` (default true) and writes `kEnterAlt` at handshake time
  (not `start()` — the socket is unconnected at componentComplete in the loopback
  topology); `ready()` gates `TuiScreenBase::doRender()` so the first frame
  renders on the handshake's `sizeChanged` (no stale 80×24); `colorTierChanged()`
  refreshes the cached tier + forces a full re-emit. Peer is qorejs-speaking;
  raw-terminal/NAWS bridging stays the tui-remote WebSocket rung. Covered by
  `tests/tui/test-tui-streamtty{,-restore,-closed,-resize}.sh`. **`LocalTerminal`**
  (QML_NAMED_ELEMENT, `import Tui`) is the script-facing handle on the LOCAL
  controlling terminal for a non-`Screen` program — it composes `LocalTtyAnsiTty`
  (RawMode termios + alt-screen + crash-safe atexit/signal restore + stdin
  QSocketNotifier + SIGWINCH) and re-exposes it as `start`/`stop`/`cols`/`rows`/
  `write` + a binary-safe `frame(type,payload)` + `input`/`resized`/`closed`
  signals — the pieces a script needs that qorejs doesn't expose to JS (raw
  termios, async byte-stdin, raw stdout). Used by `examples/tui/remote-screen-
  client.qml` to drive a `remote-screen.js --serve` host interactively.
  **§7.4 host plumbing LANDED:** qorejs `--serve <app.qml> [host:port]` (default
  `0.0.0.0:4242`) + `--remote-ui <host:port>` are first-class binary modes —
  embedded qrc docs (`app/qorejs/serve-host.js` + `remote-client.qml`, mirroring
  `repl-tui.qml`) loaded by thin `runServe`/`runRemoteUi` (`app/qorejs/remote-mode.cpp`);
  network stays in the dlopen'd `Qore.Network` plugin so the host still links only
  Core+Qml. Covered by `tests/tui/test-serve-remote-ui.sh`.
  **§6 registry LANDED earlier** (the doc's status block is authoritative):
  `s_active` is gone — `tui-screen-base.h` holds a `QSet<TuiScreenBase*> s_screens`
  plus a dedicated `s_consoleScreen`, and the guard is relaxed to
  one-CONTROLLING-TERMINAL-per-process (`TuiAnsiTty::ownsControllingTerminal()`),
  so StreamTty/Buffer/Headless screens multiply on one loop.
  **§7.3 LANDED (2026-07-27) — per-connection engine isolation, main-thread
  multi-engine.** New JS global `Session` (`lib/qore-runtime/session.{h,cpp}`,
  registered beside `Worker` in `runtime-setup.cpp` — only qore-runtime knows
  `installRuntimeOn`): an isolated `QQmlEngine` per connection over the host's ONE
  `EventTracker` (quirk #22), `installExitGlobal`/`installPosixSignals` off so a
  session cannot kill the host, and a live-engine cap
  (`RuntimeOptions::maxSessions`, env `QOREJS_MAX_SESSIONS`) that yields an
  INVALID session + `errorString` rather than throwing, so a server refuses a
  connection gracefully. `--serve` gives every client its own session
  (`serve-host.js`; a `QQmlComponent` is engine-bound, so each session compiles
  the document — the startup fail-fast is `Session.compile`). Three rules the
  design turns on: (a) **a `QJSValue` never crosses engines** — `Repl` returns
  `QJSValue`, so `Session` forwards `evaluate`/`evaluateLogged`/`complete`/
  `signature` through `QVariant` instead of exposing its `Repl`; (b) the host
  never holds a pointer into the session's object graph — a document's signals
  arrive through a generic `on(name, cb)` relay (a moc-less `qt_metacall`
  override, QQmlBoundSignal in miniature), and `load()` applies props via
  `createWithInitialProperties` so a `Screen` sees `ttyDevice` BEFORE
  `componentComplete`; (c) `destroy()` defers teardown one loop turn (it is
  normally called from inside a relay callback, i.e. inside a signal emitted by
  the graph being deleted) and the host MUST keep a reference to every live
  session (JS ownership). Cost, documented not engineered around (wui §9.6a):
  one session's SYNCHRONOUS work stalls all of them. Also made explicit: a Screen
  only exits the process on Ctrl-C when its tty `ownsControllingTerminal()` — a
  served client's Ctrl-C ends its own session, and a served document with no
  `done()` falls back to `interrupted`. Tests: `tests/test-session.js`,
  `test-session-cap.sh`, `tests/tui/test-serve-multiclient.sh`.
  Telnet transport LANDED 2026-10-04: `TelnetTty` + default `AutoTty` wrapper
  (`Screen.ttyProtocol`) — see `plans/done/005-interactive-hosting.md` Remainder 2.
  Remaining: worker-guard dissolution (§6, moot while main-thread-only),
  thread-per-connection (§7.3's other half, deferred with wui §9.6a), and §5's
  deferred sub-parts (regionHeight/clearOnExit → `TuiTerminalConfig` — no dedup
  gain; the `regionHeight` grow path — unneeded by modals), and auto-`Log.muteChain`
  when a fullscreen LogView Screen is up (from `plans/done/010-qml-logging.md`). `overlaysSupported()`
  → terminal capability LANDED with the placement flip. §7.5 (InlineRegion over
  a socket) + §7.6 (connect-time resize race) covered 2026-10-09; the region
  allocation now waits for the handshake.
