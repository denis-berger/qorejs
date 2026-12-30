# WUI on GitHub Pages — a demo that needs no installation

Status: **slices 1 to 5 done** (2026-12-28), **published** (2026-12-29, with v0.15.1):
<https://denis-berger.github.io/qorejs/>. Open: Safari and a phone. Decisions: §8.
Builds on the wasm host of `plans/027-wui-local-home.md` (§8.2) and on `--shared-state` of
`plans/033-wui-web-app.md` (§5.2).

## 1. Idea

A page at `https://<account>.github.io/qorejs/` where a visitor sees WUI documents run, reads their
source, changes it and sees the result. GitHub Pages serves files only, so `--serve-web` cannot run
there. The WebAssembly build can: the engine runs in the visitor's browser.

Not a goal: a second documentation site, or a way to deploy applications. The page shows what WUI
is; `docs/` stay where they are.

## 2. What the page must say

The demo is not how WUI is normally used, and a visitor cannot tell. So it says at the top:

> Here the engine runs in your browser (2.7 MB). Normally it runs on the device or server, and the
> browser gets HTML and a 20 KB script.

What it cannot show: the first paint from the server, a session that survives a reload, login, SQL,
`QProcess`. Some examples have "Served by qorejs --serve-web" in their footer, which is not true
here; the line around the pane has to correct it.

## 3. What was tried

On 2026-12-27, in a scratch copy: the wasm host changed to take its documents from the page and to
have several channels, headless Chrome, plain static files (`python3 -m http.server`), Qt 6.8.2.

| | Result |
|---|---|
| Today's `build-wasm/web` below `/qorejs/`, no special headers | TodoMVC renders; paths are relative already |
| Page start to the first document visible, files from the same machine | 0.2 s |
| Another document in the running engine (`Session`), until it is visible | 20 to 40 ms |
| `hello`, `todo`, `field-log`, `capabilities` | render unchanged |
| `hooks`, `dashboard` | render unchanged, from a `/proc` the page writes into Emscripten's file system |
| Two panes on one shared document (`LocalLink`, `state-publisher.js`) | a click in one shows in the other |
| A document with an error | `Session.errorString`: `app.qml:4 Nope is not a type` |
| 60 runs one after the other | 21 ms each; heap 60 MB after 10 and after 60 |
| Panes in `<iframe sandbox="allow-scripts">`, frames over `postMessage` | work, also hooks and two panes; the pane cannot reach the page around it |
| `Router.Path` in such a pane, with a `location` and `history` made by the pane | routes work (`/about`) |
| Does Pages compress `application/wasm`? | yes, gzip (seen on `webassembly.github.io`) |

Not tried: Firefox, Safari, a phone, a slow network, an endless loop in a document.

## 4. Design

```
page (site/)                 one engine, qorejs.wasm             panes, one iframe each
  list of examples   ──┐
  source, editable   ──┼─ files ─> host script ── Session "a" ── frames ──> wui.js + DOM  (user A)
  error line         <─┘              │      └─── Session "b" ── frames ──> wui.js + DOM  (user B)
                                      └─ shared document, LocalLink to each Session
```

- **One engine for everything.** It loads once. Each run ends the old sessions and makes new ones,
  as `--serve-web` does for tabs.
- **A pane stands for a browser tab.** An iframe with the unmodified `wui.js`, so an example's CSS
  cannot reach the page and the other way round. Above it a line with the pane's address: that is
  what `Router` shows.
- **The host script** takes `{ files, app, panes, shared }` from the page, mounts the files
  (`__qoreMountFiles`) and answers with nothing or the error text. It replaces the fixed `todo.qml`
  of `wasm-wui.js`.
- **Channels get an id.** `WuiInPageChannel` is one global now, with one receiver in the page.
- **Shared state** needs what `giveState()` in `serve-web-host.js` does. It moves to
  `state-publisher.js`, so the demo runs the code of the server.
- **Examples are not copied into the repo a second time.** The build takes them from `examples/wui/`.
  Only a small list (title, files, one sentence) is new.
- **`/proc` for `hooks` and `dashboard`** is written by the page and changes with time. The page says
  that the numbers are made up.

### A document from a stranger

With links that carry a document (slice 3), a visitor may run QML someone else wrote. Its engine has
no access to the page, but `Page.scripts` and hooks run as JavaScript in the pane, on an origin all
Pages sites of the account share. Hence `sandbox="allow-scripts"` **without** `allow-same-origin`
from the first slice on.

The price: `Notification` cannot get permission in such a pane; `Clipboard` and `PositionSource` need
`allow="..."` on the iframe, to be tried. `capabilities` stays out until then.

An endless loop in a document blocks the tab, since engine and page share a thread. The page
therefore keeps the text in `localStorage` before it runs it, and does not run a document from a link
or from the last visit until the visitor presses Run.

## 5. Build and publishing

- Page sources in `site/`; the build puts everything into one folder, e.g. `build-wasm/pages/`. No
  wasm file in git: 8.4 MB for every version, for ever.
- `.github/workflows/pages.yml`: Qt 6.8.2 `wasm_singlethread` with QtWebSockets and emsdk 3.1.56,
  both cached; build; browser test; `upload-pages-artifact` and `deploy-pages`. A clean
  build took 70 s here with 14 jobs, about 11 minutes of processor time, so a few minutes on a runner.
- Test: `tests/tui/test-wasm-site.sh`, by hand with `QOREJS_WEB_SMOKE=1` like the other wasm tests,
  always in the workflow. Every example renders, no error on the console, a click works, an error
  message appears.

A pushed tag `v*` publishes the page. The settings this needs once are in the status record, slice 2.

## 6. License

Qt for WebAssembly is available under a commercial license or GPLv3, not LGPL
(<https://doc.qt.io/qt-6/wasm.html>). The sources of qorejs stay MIT. The published `qorejs.wasm`
contains Qt and so is under GPLv3. The page needs a "Licenses" link with:

- the GPLv3 text, and that it applies to `qorejs.wasm`;
- the exact commit of qorejs it was built from, and the sources of that Qt version;
- the notices of what Qt contains (the kit has them as SPDX files in `sbom/`).

This is how I read it, not legal advice. The same holds for a wasm build a device serves (027), which
the docs do not say yet: one sentence there.

## 7. Slices

1. **Gallery.** Host script, channels with an id, sandboxed panes, `site/` with `hello`, `todo`,
   `hooks`, `dashboard`, their source beside them, §2 and §6 on the page, local build and test.
2. **Publishing.** `pages.yml`, a link in `README.md` and `docs/wui/README.md`.
3. **Playground.** The source is editable (a `<textarea>`, no editor library), Run, the error with its
   line, "Copy link" with the document in the `#` part of the address.
4. **Two users.** A pair of files, two panes, from `examples/wui/tickets/` of plan 033 slice 5 with an
   array where that has SQL.
5. **What is missing on the page** (added 2026-12-28).
   a. A "Traffic" view below each pane: the messages between engine and browser, with their size.
   b. `poll`: two users vote, the smallest example of a shared state, in two short files.
   c. `thermostat`: a device with a made-up temperature, operated from a phone and a wall panel.
   Both examples go to `examples/wui/` and run with `--serve-web` as they are.
6. **Later.** Safari and phone checks beyond "it renders"; a form for the settings of a device (done);
   `cli-admin` (done); a command line and the REPL (done);
   `field-log` (done). `capabilities` stays out: half of it would
   say "blocked".

## 8. Decisions

| | Question | Decision (2026-12-27) |
|---|---|---|
| D1 | One engine with sessions, or an engine per example | one: 20 to 40 ms instead of a new start, and two users need it |
| D2 | Sandboxed panes from the start | yes; later it would change how frames travel |
| D3 | When to publish | on a version tag and by hand, so the page shows a released version. Not on every push to `master` |
| D4 | Playground: own `<textarea>` or an editor library | `<textarea>`; a library is a second thing to load and to keep up to date |
| D5 | Address | the project page `/qorejs/`; a domain of its own later, if wanted |
| D6 | Publish a GPLv3 binary from an MIT project | yes, with §6 on the page (decided by the owner) |

## Status record

§3 is from a scratch copy, before anything was built.

### Slice 1, gallery (2026-12-27)

`site/` is the page, the wasm build makes `build-wasm/pages/` of it (`build-wasm/site/` would be
CMake's own folder for `site/`). To look at it: `python3 -m http.server -d build-wasm/pages`.

What is different from §4, or was open there:

- **A pane gets the text of the files** from the page and makes its stylesheets and scripts of it.
  A script then runs with the made-up `location` and `history` as parameters: the "nav" hook of
  `dashboard` reads `location.pathname`, and a sandboxed frame can neither change its address nor
  have `location` replaced. It is also what slice 3 needs for an edited CSS or JS file.
- **`wui.js` has one new option**, `asset` (url -> url). Capability elements name
  `/_qore/mod/Wui/capabilities.js`, which is not at that address here.
- **Links stay in the pane.** With a `<base>`, `#/active` in `todo` would have left the page.
- Back, Forward and Restart are above the pane; the history is the pane's own.
- The page names its mode in `window.__qoreApp`, so its address is free for `#todo`.
- `?app=wui` of `wui-wasm.html` (TodoMVC in the page) is gone, the gallery shows it. Without `?app=`
  that page now opens the phone-local home.
- Copying to the clipboard works in a pane with `allow="clipboard-write *"`. `Notification` says
  "blocked", as expected.
- The temperature of `dashboard` is made up like `/proc`, its host name is "emscripten". Kill refuses,
  since there is no `QProcess`.
- `giveState()` has not moved yet, that comes with its first user in slice 4. The host script has the
  list of panes already.

Test: `tests/tui/test-wasm-site.sh` (11 s), also at 390 pixels and in dark. It fails for anything on
the console and for every file that is asked for and not there.

Measured: 1000 restarts of `hello` take 25 ms each and end at 72 MB of heap, of `dashboard` 38 ms
and 104 MB. Every new set of files costs more, since mounted files stay: with a mount for each run
it was 61 ms and 125 MB after 850 runs of `dashboard`. The same files are therefore mounted once. In
the playground every edit is new; that is good for some hundred runs.

Firefox 153 ESR, headless, on this PC: all four examples, routes, Back, the sandbox. One line on its
console, a refused sound; that was a Firefox extension of the KDE desktop, which plays it once more. Not tried: Safari, a phone.

### Slice 2, publishing (2026-12-27)

`packaging/ci-site.sh` does the work, `.github/workflows/pages.yml` calls it and publishes, for a tag
`v*` or by hand (D3).

- The tools that run during the build are Debian's Qt, which has the version of the kit (6.8.2). So
  only Qt for WebAssembly and Emscripten are downloaded, 1.5 GB, and kept in the workflow's cache.
  When Debian moves on, the script says so and stops.
- Emscripten is 3.1.56 there, what Qt 6.8.2 was built with.
- The test needs a qorejs with the HttpServer plugin: built first, without the other plugins. The
  script fails if the test is skipped.
- `?v=<hash of all files>` on everything the page loads. A folder per version would have been a 404
  for a page a browser still has. A query is not.
- The license page takes the commit from `GITHUB_SHA` when there is no git checkout.

Tried in a clean Debian 13 root made with `mmdebstrap`, without git as on GitHub: about 3 minutes with
14 processors, 20 minutes of processor time, the page test passes in Debian's Chromium. The other
wasm tests pass with that build, too.

What the repository needs once, done by the owner on 2026-12-29:

1. It is public.
2. Settings, Pages, Source: "GitHub Actions".
3. Settings, Environments, `github-pages`: a deployment rule for tags `v*`. GitHub recommends one
   for the default branch only, and a tag would then be refused.

Published with v0.15.1 (`fe003db`), the first run of the workflow. `wasm-site-check.js` passes against the
published page in Chrome, all steps.

### Slice 3, playground (2026-12-27)

Every file of an example can be changed, the stylesheet and the script, too. Run or Ctrl+Enter starts
it, Reset takes the changes back.

- **What does not run by itself:** a changed example that comes back, and a document from a link. Both
  wait for Run. Changes go to `localStorage` with every key, before anything runs, because an endless
  loop takes the page with it. Tried in Chrome: the tab closed, the page opened again, the loop is
  there and waits.
- **Messages** are under the pane: what the document and its scripts print, and errors. A place such as
  `hello.qml:43` is a button that selects the line. The engine names its own folder for the files
  (`qrc:/qore-memory/5/`), which is left out.
- **"Copy link"** gives `#doc=` and the files, `deflate-raw` in base64url. For an example nobody changed
  it is `#hello`. A link is checked before it is shown: names, sizes (1 MiB unpacked), a `.qml` first.
- **Storage** is one entry per example and one for the last link. A pane has an origin of its own and
  cannot read it.
- TodoMVC's autofocus must not take the cursor out of the source with every Run. Chrome 159 refuses it by
  itself, 156 does not, so `pane.js` does (`keepFocusOut()`, 2026-12-28).
- Found on the way: `wui.js` reported an error in a hook by its `stack`, which has no message in
  Firefox. It now gives the console the error itself.

Tested in Chrome (wide, 390 px, dark) and Firefox. Not tried: Safari, a phone.

### Slice 4, two users (2026-12-28)

"Two users" on the page is `examples/wui/tickets/` in two panes, the browsers of ada and ben, side by
side or, on a phone, one below the other. Each has its own address, Back and Forward.

- **Five of its six files are those of the example.** `site/tickets.qml` stands in for the one with
  SQL. It is a second copy of the rules, so `tests/test-wui-tickets-demo.js` gives both documents the
  same calls and compares the answers, the refusals, `changed()` and `openCount`.
- **`giveState()` became `share()` in `state-publisher.js`**, together with the making of the module.
  `--serve-web --shared-state` and the page run the same code.
- **The user of a pane is `Page.principal`**, given by the page. A document with a shared file always
  gets these two users; no other example has a name.
- **A link carries the name of the shared file**, too: `{ files, shared }` instead of the bare list of
  slice 3. Nothing was published, so older links need no care.
- The shared document can be changed like every other file. An error in it is reported before a pane is
  opened: `could not load tickets.qml: tickets.qml:17 Syntax error`.
- Run starts with the first tickets again, since the array goes with its run.

Measured in Chrome: 51 ms for a restart with both panes, `hello` 25 ms at the same time. The heap is at
104 MB after 200 runs and after 760.

Tested in Chrome (wide, 390 px, dark) and Firefox. Not tried: Safari, a phone.

### Slice 5a, the Traffic view (2026-12-28)

One line below each pane, `site/traffic.js`: "Traffic: start 11.6 KB, then ↑ 45 B ↓ 157 B" after a click
in `hello`. Open, it lists the messages in words (`span.count text: "1 click"`), and a message opens to
show itself as JSON. Clear begins again, to see what one action costs.

- **It belongs to the pane**, as the connection does to a browser. With two users one sees that ben
  gets the new ticket of ada and sent nothing for it. The panes open and close it together, and it stays
  as it was for the next run.
- **"Start" is what comes before `ready`**, 9.5 KB of it the table of elements. A server puts the same
  into its first page, beside the HTML (17.5 KB for `hello`).
- `ping` and `pong` are left out: they come from a quiet page and would look like an answer.
- A line between two messages is a pause of 150 ms or more.
- What a pane sends may be anything, so it is shown as text, and no message can break the list.
- At most 500 messages are kept.

Measured in Chrome with `dashboard`, which has the most messages: a restart takes 39 ms with the view
closed, as before, and 57 ms with it open. The heap is at 124 MB after 400 restarts and after 1178.

`tickets.css` says `color-scheme: light dark` now. Its scrollbars were white in the dark.

Tested in Chrome (wide, 390 px, dark) and Firefox.

### Slice 5b, the poll (2026-12-28)

`examples/wui/poll/`: `poll.qml` has the votes, `app.qml` is what a browser shows, together about 70
lines of code and comments. On the page it comes before the ticket system, whose tab is now called
"Tickets"; "Two users" fits both.

- **It asks for the results again** when `changed()` comes, as the tickets do. The first version had
  the votes in a property, which did not work: `State` passes on numbers, texts and bools only, and
  left the rest out without a word. `--shared-state` now names such properties when it starts.
  Passing on lists and objects as well would make for shorter documents. It is left as it is: it would
  also show the lists of every `--serve-state` device to the network, which nobody asked for.
- **Without a login** each tab is a guest with a number of its own, so two windows are enough to try it.
- `tests/tui/fake-tab.js` is the browser tab of the tickets test, now for all examples;
  `tests/tui/test-wui-examples.sh` starts an example as its header says and lets two people use it.
- The page test failed once: its looks into a pane counted as a gesture of the user, which allowed
  TodoMVC's autofocus to take the cursor out of the source. Only what stands for an action does now.

Tested in Chrome (wide, 390 px, dark) and Firefox.

### Slice 5c, the thermostat (2026-12-28)

`examples/wui/thermostat/`: a panel for the wall at `/panel` and a page for a phone at `/`, both on the
one device of `thermostat.qml`. Everything that has to go on without a page is in there: the limits of
the target, the decision to heat, and the room, which is made up.

- **The temperature is mirrored in tenths.** The room changes every second, but a browser hears only of
  a change it can show.
- **A slider that is moved from elsewhere** must not write back what it was just told, or it could
  undo what another browser has changed meanwhile: `if (Number(value) !== thermostat.target)`.
- **A pane can start at an address.** `browsers` of an example says whose panes there are, who is logged
  in and where each begins: "wall panel" at `device.local/panel`.
- **A link names the example it was made from** (`{ files, example }`) instead of its shared file. That
  gives the panes, their names and addresses. A link to an example that is gone says that it is of another
  version of the page.

Tested in Chrome (wide, 390 px, dark) and Firefox. Not tried: Safari, a phone, and on a wall.

### Slice 6, a form for the settings of a device (2026-12-28)

`examples/wui/settings/`: `settings.qml` is the device, `app.qml` the form, `Field.qml` a field with its
label and its error.

- **The page has only the changes**, `{ name: value }`, and shows the device for all other settings. So
  "not saved", Discard and "somebody else saved" need no code of their own: an unchanged field follows,
  a changed one stays. Of two people who change the same setting, the last one to save wins.
- **The device decides.** Its properties are `readonly`, `save(changes)` checks all of it and saves all or
  nothing. It returns what is wrong by setting, also where two settings do not go together.
- **Errors come with Save** and go away as soon as they are corrected: after a mistake each change asks
  `check()`, so the gateway is right again when the address is corrected.
- In one browser on the page, although it has a shared document.

### Slice 6, the admin page (2026-12-28)

`examples/wui/cli-admin.qml` with `admin-tree.js`, the same files as on a device.

- **`CliWeb` is in the wasm build**, linked in like `Wui`, and `lib/cli.js` is in the binary at `:/lib/`:
  a document of the page is in `:/qore-memory/<n>/`, so its `../../lib/cli.js` leads there. Both add 58 KB
  to the download (2.80 to 2.85 million bytes).
- **No SQL needed.** `openDb()` returns `null` where `qore:sql` cannot be loaded, says so, and the users are
  `cli.array` rows. That is no special case for the page: the Sql plugin is optional on a device, too.
- **A pane asks for a module's file with or without the leading slash**; `CliView` names its stylesheet
  `_qore/mod/CliWeb/cli.css`. `proc.js` has `/proc/mounts` and `/proc/net/dev` now.
- It starts at `device.local/#/config/user`, the table that can be changed.

### Slice 6, the field log (2026-12-28)

`examples/wui/field-log.qml`, unchanged. Where the visitor is stays out of reach of an example: a document
may come from a link somebody was sent. So the iframe says `geolocation 'none'`, and `site/ride.js` puts a
bicycle ride round a park where `navigator.geolocation` was. The test grants the page the permission and
sees that the page could have a position and a pane still gets none.

### Slice 6, the command line and the REPL (2026-12-30)

Two more tabs with a terminal: `#cli` is the tree of the admin page at the prompt of `cli.runTui()`, `#repl` the
prompt of `qorejs -i`. `site/cli.qml` and `site/repl.qml` are pages for this site only, like `site/gallery.qml`:
both prompts run any JavaScript, so there is no example that serves them to a network.

- **`cli.runTui(core, { ttyDevice })`** is new; the rest was there. `repl-tui.qml` comes out of the binary as it is.
- **The REPL can change its page**, since it is in the same engine: `page` is a global there.
- **The lines to try** are written to the `Terminal` and not logged by the prompt: `log()` before the browser has
  told its size is lost, `write()` is kept.
- What a promise or a timer prints later is below the pane, not in the terminal.
- `Terminal` has no scrollback, so what leaves it at the top is gone.

### After publishing: size and colours (2026-12-29)

- **The page is as large as the window**, without a limit for its width. The source and the result take 80 %
  of its height, 90 % with three panes. Only text to read keeps the width of a column.
- **The source has colours**, `site/highlight.js`, for QML, JavaScript and CSS. It stays a `<textarea>` (D4),
  which has one colour: its letters are invisible, and `#colors` behind it shows the same text. Whatever moves a
  letter has to be the same for both, so the kinds differ in colour only. The page test compares the two, and
  found a class `name` that was bold in the bar of a pane.
- **The text may be a stranger's**, and is coloured before anybody presses Run. So it becomes text nodes and
  never HTML, no text takes longer than its length, and above 100,000 characters there are no colours.
- Measured with `dashboard.qml` (28 KB, the largest one): 14 ms for a key in Chrome, 17 ms in Firefox. The layers
  are the same to the pixel in Firefox and at the top of the source in Chrome; with a zoom of 125 % Chrome
  has them up to one pixel apart.

Tested in Chrome (wide, 390 px, dark) and Firefox. Not tried: Safari, a phone.
