# TUI in a browser — a terminal as an element of WUI

Status: **done** (2026-12-28). Checked in Chrome, Firefox and Chrome on Android; Safari is not tried. Decisions: §7.
Builds on `plans/020-wui.md` (client hooks), `plans/011-tui-terminal-abstraction.md` (`ttyDevice`,
`StreamTty`) and, for the demo page, `plans/034-wui-github-pages.md`.

## 1. Idea

A TUI application draws into a terminal, and a terminal can be a part of a web page. So the same
`.qml` that runs over SSH could run in a browser tab, without an SSH client and without a second
user interface. Three uses:

1. **A `Terminal` element for WUI.** A document places it like any other element and connects a TUI
   `Screen` to it. It also shows other streams of a terminal: a serial line, RTT, a log with colors.
2. **The demo page shows TUI**: the gallery in a tab, and the thermostat of `examples/wui/thermostat/`
   with a third face, a terminal, next to the panel and the phone.
3. **Remote TUI in the browser**: an application made for `--serve` opened with a browser.

Not a goal: a replacement for xterm.js. What TUI sends is known and little. A shell with `vim` in it
needs more (§6).

## 2. What was tried

On 2026-12-28, in a scratch copy: TUI and Yoga 3.2.1 built for WebAssembly, `examples/tui/tui-gallery.qml`
unchanged inside a WUI page on the demo page, and a terminal of about 100 lines of JavaScript as a
client hook. Chrome only.

| | Result |
|---|---|
| Yoga with Emscripten, Qt 6.8.2 kit | builds unchanged |
| TUI modules linked in like `Wui` | two CMake targets changed, no C++ |
| The gallery | draws, answers mouse and keys, nothing on the console |
| From a key or click to the picture | 9 to 28 ms |
| Download, gzipped | 3.04 instead of 2.85 million bytes |
| Traffic of a page where nothing moves | 0, was 810 bytes/s (below) |
| Traffic of the page with 4 spinners and a moving bar | 3.8 KB/s in 29 messages/s |

The trial found a fault in TUI: a render that changed nothing one can see still sent 10 bytes, and the
gallery renders 13 times a second for a bar on a hidden page. `present()` now sends nothing then
(`tests/tui/test-tui-still-frame.js`).

What the trial did badly and the element has to do right: it asked for new output every 25 ms and kept
all of it for ever (`QOREJS_TTY=buffer` is for tests), a resized window did not resize the terminal, no
paste, no wheel, no cursor, and wide characters took one cell.

Not tried: Firefox, Safari, a phone, a TUI served by `--serve-web`.

## 3. The element

```qml
// app.qml                                    // Gallery.qml: import Tui, a Screen
import Wui
Page {
    Terminal { id: term; attrs: ({ "aria-label": "Gallery" }) }
    Gallery { ttyDevice: term.device }
}
```

```
Screen ── StreamTty ── term.device (QIODevice) ── push / emit ── terminal.js ── cells ── <pre>
          (exists)      (new, lib/wui)             (exists)       (new)
```

- **`device` is a `QIODevice`**, so `Wui` and `Tui` know nothing of each other, as now. TUI needs no new
  way in: `ttyDevice` and the protocol of `StreamTty` (keys, resize, handshake) are what `--serve` uses.
  The device says itself that it speaks this protocol, so a document need not.
- **Nothing is drawn before the browser is there.** `StreamTty` waits for the handshake, which has the
  size in cells and the colors. The first HTML from the server has an empty box.
- **For other streams**: `write(data)` and the signal `typed(text)`, for a serial line or RTT. The last
  64 KB are kept for a page that is reloaded.
- **Output becomes text in C++**, with a decoder that keeps half a character until the rest comes.
  What is written within 16 ms goes out as one message.
- **`terminal.js` is a file of the module**, like `capabilities.js`: a page without a `Terminal` does not
  load it. It understands what `ansi-emitter.cpp` and `restore-sequences.h` send, and skips every other
  sequence. It repaints only the lines that changed.
- **A size in cells** comes from a measured character and a `ResizeObserver`. CSS sets the size of the box,
  and nothing else does: a number of columns set by the document would be a second truth.
- **Input**: keys, text of an input method, paste (as text, control characters removed), mouse and
  wheel when the application asked for the mouse. Without that the mouse selects text.

Two things had to be solved:

- **A second handshake must draw everything.** After a reload the browser is empty, but the size and the
  colors are the same, so `present()` found no difference and the page stayed empty. Now `StreamTty` tells
  the screen (`restarted()`), which sends its modes and a full frame (`test-tui-streamtty-restart.js`).
- **Leaving with Tab.** TUI uses Tab itself, so a page with a terminal is a trap for the keyboard. A way
  out is needed that the page names. Browsers keep Ctrl+Shift+Tab for themselves, and a single Escape
  belongs to the application: it is Escape, Escape, Tab.

### Safety

What a terminal shows may come from a device or a log and is not to be trusted. `terminal.js` makes
text nodes, never HTML. It ignores titles, links and the clipboard (OSC 0, 8, 52), and never answers a
request by itself, since such an answer would arrive as typed text. The element keeps at most 1 MiB for a
browser that does not read, then drops it and asks for a full frame.

## 4. The demo page

- **TUI in the wasm build**: `lib/tui` and `lib/tui-qml` become static there, like `Wui`. Yoga has to be
  built for WebAssembly first, by `packaging/ci-site.sh`, from the release and the checksum that
  `buildroot/package/yoga/` has. Yoga is MIT and goes onto the license page.
- **A tab "TUI gallery"** with the gallery, unchanged. Its own timer calls `Qt.quit()` after two minutes,
  as Ctrl+C does: the page says that this ends nothing. And a tab "Terminal" with
  `examples/wui/terminal/`, whose processes are made up.
- **The thermostat with a third pane**, "in the cellar", at `device.local/terminal`: a small
  `Screen` with a bar and two buttons on the same `Thermostat` as the others. It shows best what the
  parts are for: one device, three faces, one state. Tried on `--serve-web --shared-state`: a file that
  imports `Tui` and `State` sees the thermostat, and a target it sets is on the page of a browser.
- **On a phone** a terminal is poor: small characters, no arrow keys. The page says so there.

## 5. Remote TUI

`--serve` sends the bytes of a terminal over a WebSocket already, but has no page and no login for a
browser: its token travels in a header, which a browser cannot set for a WebSocket.

Proposed: **`--serve-web` takes a document that is a `Screen`** and puts it into a page with one
`Terminal`.

```
qorejs --serve-web examples/tui/remote-dashboard.qml
```

Login, https, a web server in front, the check of host and origin, limits and a session that survives a
reload are then the ones `--serve-web` has, and no second copy of them has to be kept safe. `--serve`
stays as it is, for `--remote-ui` and telnet.

To check: Ctrl+C and `Qt.quit()` in a served screen must end that session and not the server.
On GitHub Pages this can only be shown in one browser; the text of the page says what is different.

## 6. Slices

1. **`Terminal`**: element, device, `terminal.js`, the full frame after a second handshake, an example
   `examples/wui/terminal/` for `--serve-web`, a page in `docs/wui/`. Tests: `terminal.js` against
   `VtParser` with the same bytes, and Chrome with a reload and a resize.
2. **The TUI tab** of the demo page, with Yoga in the build.
3. **The thermostat's third face**, on a device and on the demo page.
4. **`--serve-web` for a `Screen`** (§5).

Later, when something needs it: a real shell in the browser. That needs scrollback, more sequences and
answers to requests, so either `VtParser` on the server that sends cells, or xterm.js. And a shell on a web
page is a decision about security first.

## 7. Decisions

| | Question | Decision (2026-12-28) |
|---|---|---|
| D1 | Own terminal or xterm.js | own, for what TUI sends: a few KB, nothing to keep up to date. xterm.js 6.0 is 121 KB gzipped and does more than is needed |
| D2 | Name of the element | `Terminal`. TUI has a widget with this name, but a file that imports both modules has this with `Button` and `Label` already; TUI goes into a file of its own |
| D3 | Bytes in JSON messages, or a binary channel | JSON, gathered for 16 ms. Binary only if a measurement asks for it |
| D4 | Remote TUI: `--serve-web` takes a `Screen`, or `--serve` gets a page and a login | `--serve-web`, one place for logins |
| D5 | wasm build without Yoga | builds without TUI and says so; the demo page then has no TUI tab. Only `ci-site.sh` insists on it |
| D6 | One terminal, several browsers (`--broadcast`) | refused in the first version, as `PositionSource` is: two windows have two sizes |
| D7 | Order | as in §6. The demo page before remote TUI, since it is what others see first |

## Status record

§2 is from a scratch copy; of it only the change to `present()` is in the repo.

**Slice 1** (2026-12-28): `lib/wui/wui-terminal.*`, `lib/wui/web/terminal.{js,css}`, `examples/wui/terminal/`,
`docs/wui/README.md#terminal`. Found on the way and fixed: a second handshake (above).

- `tests/test-wui-terminal.js`: `terminal.js` and `VtParser` get the same bytes and must have the same
  picture; character widths, keys, mouse, copy, output faster than the browser, a `Screen` on it.
- `tests/tui/test-wui-terminal.sh`: the example over `--serve-web`; with `QOREJS_WEB_SMOKE=1` in Chrome with
  real keys and mouse, a reload, a lost connection, other sizes.
- Tried by hand: Ctrl+C in the terminal, `Qt.quit()` in the document and a `Terminal` that is removed leave
  the server running. A `Qt.quit()` in a served document does nothing, which matters for §5.

**Slice 2** (2026-12-28): `packaging/yoga-wasm.sh` (release, checksum and patch of the Buildroot package; 4 s),
`lib/tui` and `lib/tui-qml` static in the wasm build, `site/gallery.qml`, the two tabs, Yoga on the license
page. The engine is 3.04 instead of 2.87 million bytes, gzipped. Without Yoga the build works and the page
has neither tab (both cases run through `test-wasm-site.sh`).

- Found by the pictures and fixed: with the cursor near the right edge the browser scrolled the terminal to
  its hidden field, and a click hit the wrong cell. `overflow: clip` instead of `hidden`.
- `Session` has a signal `quitRequested(code)` for `Qt.quit()` and `Qt.exit()` in it. §5 needs that, too.
- `packaging/ci-site.sh` in a clean Debian 13 found two faults: Yoga was built with Make, which is not there,
  and in Chromium 156 an example that starts took the cursor (`plans/034-wui-github-pages.md`).

**Slice 3** (2026-12-28): `examples/wui/thermostat/Cellar.qml`, at `/terminal`, on a device and in a third pane.
What the thermostat is doing is now said by `thermostat.qml`, once for all three.

- `app.qml` names `Cellar`, so it needs Tui: a page without Yoga does not have the thermostat, either.
- A browser draws nothing in a frame that is out of sight, so a third pane below the two others looked
  empty to a test. The first pane is now as high as the two others together, and all three are in sight.

**Slice 4** (2026-12-28): `--serve-web` takes a `Screen`: `app/qorejs/web-screen.qml` is the page around it, and
the host does with that page what it does with any other.

- What a document is, is known before it runs: `Session.rootHas(url, "ttyDevice")` makes its objects and stops
  there (`QQmlIncubator`, aborted in `setInitialState()`). Loading a `Screen` to look at it would have taken the
  terminal of the server.
- The end of a screen (`done()`, Ctrl+C, `Qt.quit()`, `Qt.exit()`) closes the connection with 4003. The tab says
  that the program has ended and does not connect again, which would start it anew.
- Found in Chrome and fixed: after a reload the keyboard was not in the terminal. The page puts it there for
  each browser that comes.
- `require("./x")` in a screen looks beside the screen and not beside the page around it (`Session.rootDir`).
- All 57 screens of `examples/tui/` were served once: each draws, and the server says nothing about it.

**Other browsers** (2026-12-28): the owner used it in Chrome on Android, "looks ok". Firefox 153 ESR passes the same
checks as Chrome, with its own keyboard and mouse events: `QOREJS_BROWSER=firefox` for `test-wui-terminal.sh`,
`test-wui-screen.sh` and `test-wasm-site.sh`. They are written for Chrome's DevTools protocol, and
`tests/tui/firefox-cdp.js` passes their calls on as WebDriver BiDi. Nothing in the terminal had to change. Found on
the demo page: on a narrow screen the buttons of `examples/wui/settings/` covered the second line of an error.

`Qt.quit()` now ends a session of `--serve`, too (`test-serve-quit.sh`), so a screen needs no `done()` for it.

Not tried: Safari.
