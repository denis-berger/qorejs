# Wui — web UIs in QML

`import Wui` gives you HTML elements as QML types. The document runs on the
device inside qorejs; a browser renders it. State, logic and every privileged
call (`Fs`, `Sql`, `Process`, …) stay on the device. The browser only draws DOM
and reports what the user did.

```qml
import Wui

Page {
    id: page
    title: "Hello"
    property int clicks: 0

    H1 { text: "Clicked " + page.clicks + " times" }
    Button { text: "Click me"; onClicked: page.clicks++ }
}
```

```bash
qorejs --serve-web hello.qml            # http://<device>:4242/
```

Wui is the third widget world beside the terminal's `Tui`. Like `Tui`, it is a
standalone QML plugin (pure Core+Qml, no QtQuick): it loads in any QML host.
`qorejs --serve-web` is the host that connects it to browsers. Design notes:
`plans/020-wui.md`; the client-facing contract (vocabulary semantics, wire
protocol, client profile) is specified in `docs/wui/spec.md` — a client
implements the spec, not the web client's behavior.

> **Status — rung 1 complete.** Elements, the tree-sync, events, input-owned
> values, the inbound whitelist, login, the keyed `Repeater`, `focus()`,
> `Router`/`Route`, `Viewport`, sanitized `html`, reconnect that keeps the
> page in place, broadcast mode, client hooks, server-side first paint.
> TodoMVC runs (`examples/wui/todo.qml`).

## Examples

| | |
|---|---|
| `examples/wui/hello.qml` | the basics: bound text, a button, the two-way input idiom |
| `examples/wui/todo.qml` | TodoMVC: the keyed `Repeater`, edit-in-place, `focus()`, hash-route filters, `html` |
| `examples/wui/dashboard.qml` | a device dashboard: live `/proc` data, path-mode `Router` + `Route`s with deep links, `Viewport`, a canvas chart (client hook), a kill-confirm `Dialog`, SVG ring gauges, a `Meter` and a `Details`, `perViewer` navigation under `--broadcast`, a notice board shared by every viewer, alarms as a `Notification` + `SoundEffect` on every viewer |
| `examples/wui/capabilities.qml` | [capability elements](#capability-elements): `Clipboard`, `Notification` and `SoundEffect`, each with its permission state live, every action click-bound and through the device |
| `examples/wui/field-log.qml` | a field log from the phone's position: `PositionSource` tracking with `distanceTo()`, named marks, CSV out through `Clipboard`, optionally appended to a file (`FIELD_LOG`) |
| `examples/wui/poll/` | [shared state](#shared-state) at its smallest: two short files, and a vote shows in every tab |
| `examples/wui/settings/` | a form for the settings of a device: the page has only what was changed in it, `settings.qml` checks and saves all or nothing ([shared state](#shared-state)); a field with its error as a component, a `Fieldset` that is off |
| `examples/wui/thermostat/` | a device with three faces, a wall panel (`/panel`), a page for a phone and a terminal (`/terminal`, a screen made with Tui), on one [shared state](#shared-state): a slider and buttons that move each other, an SVG gauge |
| `examples/wui/terminal/` | [a terminal in the page](#terminal): a screen made with Tui that also runs in a real terminal, and lines of text with colors |
| `examples/wui/tickets/` | a web application: tickets in an SQLite database, users, an address for every ticket and for the filter (`Router.Path`), [shared state](#shared-state) that shows a change in all tabs |
| `examples/wui/hooks.qml` | [client hooks](#client-hooks): a log that follows new lines, a `<canvas>` chart whose clicks come back as a signal, copy to clipboard |
| `examples/wui/cli-admin.qml` | a web admin page generated from a `lib/cli.js` command tree with the `CliWeb` module — see [cli-web.md](cli-web.md) |
| `examples/wui/device-app.qml` | one app, several homes: touches the device only via `import Device` (the older name of `import State`) — device-hosted (`--serve-web --device examples/device/device.qml`) or engine-in-the-browser (WebAssembly build, `wui-wasm.html?app=remote`; see the file header and `plans/027-wui-local-home.md`) |

```bash
qorejs --serve-web examples/wui/dashboard.qml --web-root examples/wui/web --broadcast
```

**In the browser, without a server:** `hello`, `todo`, `poll/`, `tickets/`, `thermostat/`, `settings/`,
`hooks`, `dashboard`, `cli-admin`, `terminal/`, `field-log` and the gallery of Tui are at <https://denis-berger.github.io/qorejs/>,
their source beside them, to change and run. `poll/` and `tickets/` are in two
browsers side by side, `thermostat/` in three; `tickets/` and `cli-admin` have an array instead of the database, and the
position in `field-log` is made up. "Traffic" below an example
lists what engine and browser send each other, with the size of each message. On that page the
engine runs in the browser as well, which is good for a look and not how an app is served. The page
is static files, made by the WebAssembly build:

```bash
python3 -m http.server -d build-wasm/pages     # http://127.0.0.1:8000/
```

Those with a [terminal](#terminal) are there if that build found Yoga, the layout engine of Tui:
`packaging/yoga-wasm.sh`, before CMake is run, downloads and builds it.

## Running

```bash
qorejs --serve-web <app.qml> [host:port] [--web-root <dir>]
                   [--device <doc.qml> | --shared-state <doc.qml>] [--broadcast] [--no-ssr]
```

`--shared-state <doc.qml>` gives all tabs one instance of a document, for what they
have in common: see [Shared state](#shared-state).

`--device <device.qml>` makes the app's `import State` resolve to proxies of
an in-process instance of that device document: the same app that runs
against a remote device under `--remote-state` (see
[device state](../tui/15-device-state.md)) runs on the device itself, no
socket in between. The proxies are generated from the device's interface
exactly as `--serve-state` publishes it (`_`-prefixed members stay private):
properties mirror live, methods return Promises, signals are forwarded,
writes go through `set<Name>()`. The device document must use module imports
only (it is copied into a generated module). There is one device instance per
session engine, so exclusive hardware (a serial port, a J-Link) wants
`--shared-state` instead, or `--broadcast`.

The document may also be a Tui `Screen`: it gets a page of its own, with one [terminal](#terminal) as
large as the window. See [In a browser](../tui/14-remote.md#in-a-browser).

| Path | Serves |
|---|---|
| `/` | the page: the document [rendered on the server](#first-paint) into `<div id="wui">`, the outage veil, the login form |
| `/_qore/wui.js` | the DOM patcher |
| `/_qore/mod/<URI>/…` | the `web/` folder of a QML module on the import path, qrc or disk (e.g. `/_qore/mod/CliWeb/cli.css`) — see [Styling](#styling) |
| `ws /wui` | one session per browser tab (or one shared document: `--broadcast`) |
| `/_qore/login`, `/_qore/logout`, `/_qore/session` | [browser login](../tui/15-device-state.md#browser-login), same as `--serve-state` |
| anything else | the `--web-root` directory, if you gave one (stylesheets, images). Any other path a browser navigates to gets the page, rendered at that path, so a deep link into a [`Router`](#routing) app works |

Relative URLs in the document (`stylesheets: ["app.css"]`, `Img { src: "logo.png" }`)
resolve against the app root (the shell sets `<base href="/">`). So they keep
working on a deep link like `/proc/1`.

**Each browser tab gets its own instance of the document** (one `Session`, an
isolated engine). Two tabs do not share state; for that there is
[`--shared-state`](#shared-state).
`QOREJS_MAX_SESSIONS` caps live engines. Every engine runs on one thread, so a
handler that blocks (a long synchronous `Sql` query) stalls every browser. Move
that work to a `Worker`. `tests/tui/wui-stall-probe.sh` measures both the stall
and the per-event cost on your hardware.

**A tab that reconnects gets its instance back.** A wifi blip, a server-side
socket reset or a reload all count. The instance outlives its connection by a
grace period: `QOREJS_WEB_GRACE` seconds, 30 by default, and 0 ends it at once.
The tab keeps a session id in `sessionStorage` and presents it when it
reconnects. Within the grace period, the same login gets the same instance and
its whole state. The server re-sends the whole tree and the browser **keeps
its page**: it matches the re-send to the elements it has by id and changes
only what differs, so the focused field, its caret, half-typed text, scroll
positions and mounted [hooks](#client-hooks) are untouched. What the document
changed meanwhile is patched in. If it changed a field the user was typing in,
the document's value wins. A reload also gets the same instance: the server
renders the page from it (below). After the grace period, a reconnect is a fresh
instance.
A detached instance still counts against `QOREJS_MAX_SESSIONS`. During an
outage the page is veiled, and clicks are dropped, not queued.

A device that loses power or leaves the network closes nothing, and a browser
alone notices only after minutes. So the page asks a device that has been quiet for
10 seconds for a sign of life, and goes under the veil when none comes within 5
more. The device answers from its one thread: a handler that blocks it for longer
than that looks the same.

### First paint

**The page arrives with the document already in it.** The server answers the
page request by creating the tab's instance and rendering it to HTML. The
browser shows that at once, styled (its stylesheets are in the `<head>`), before
any script runs or any socket opens. The patcher then takes over the elements
that are there instead of building new ones, and the socket picks up the
instance the page was rendered from. Anything that changed in between is
patched in place, like a reconnect. Text typed before the socket opened, or before
the script ran, is kept and sent. Until the socket is open, clicks do nothing; the "Connecting…" veil
appears only if that takes more than 3 seconds.

A reload renders the tab's own instance, so its state survives: on the way out
the tab leaves its session id in a 10-second cookie (`wui_resume_<port>`), and
the page request presents it. A new tab, or a reload more than 10 seconds
later, gets a fresh instance. An instance rendered for a page that never
connects ends after `QOREJS_WEB_GRACE` seconds, but at least 10.

What the server cannot know, it guesses and the browser corrects:
- a `Router` in **path** mode renders the requested path; in **hash** mode the
  fragment never reaches the server, so the page renders the location the tab
  reported last (`wui_loc_<port>` cookie, kept a year) — usually the right
  route, and when the address bar disagrees the page stays veiled until the
  socket corrects it, then switches;
- a `Viewport` renders the breakpoint the tab reported last
  (`wui_bp_<port>` cookie), else its fallback, then follows the real window.

You get the empty page instead (filled once the socket is open) with
`--no-ssr`, when the app needs a login and the browser has no session, when
`QOREJS_MAX_SESSIONS` is reached, and for a request addressed by a host name
this server does not trust. Only IP addresses, `localhost`, the host's own
`<hostname>.local`, that of `QOREJS_PUBLIC_URL` and the names on
`QOREJS_ALLOW_ORIGIN` are trusted: a page request carries no `Origin`, and a
DNS-rebinding page addressed by its own name could otherwise read the document.
Under `--broadcast`, every page request renders the one shared instance.

A server render costs an engine, so it is budgeted. Only a browser's page load
gets one: a `GET` with `Sec-Fetch-Mode: navigate`, or, from a browser that
does not send that header, an `Accept` naming `text/html`. A `fetch`, a
prefetch, a `HEAD` or plain `curl` gets the empty shell. A rendered engine
waits 10 s for its socket. At most 4 such engines wait per client address,
and at most half of `QOREJS_MAX_SESSIONS` wait in all, so sockets always find
room. Past that, the page is the empty shell, which still works. Use
`--no-ssr` to turn rendering off altogether.

A browser that leaves more than `QOREJS_MAX_BACKLOG` MiB (default 8) unread is
disconnected, and one that sends a message over `QOREJS_MAX_MESSAGE` MiB (default 4) too;
`0` turns either limit off. The page reconnects by itself.

**`--broadcast`** serves ONE instance to every browser: a dashboard, a kiosk,
a status board. Every viewer sees the same state and can drive it, and one
viewer's typing shows up on the others. In this mode `Page.broadcast` is true,
`Page.viewers` counts the browsers, and `Page.principal` is empty, since there
is no single viewer to name. The route is shared too: a newcomer is moved to the
document's current path. `Viewport` stays at its fallback, because there is no
single window to follow.

On a server with Apache or nginx, see [Behind Apache or nginx](deploy.md).

Keep `--web-root` to assets only. The document's source is never served unless
you put it there.

## Shared state

A web application keeps its data in one place, a database mostly, and every tab shows it. Write that
place as a document of its own:

```qml
// tickets.qml: one instance per server, the only file that knows SQL
import QtQml

QtObject {
    readonly property var _sql: require("qore:sql")
    property var _db: null
    property int count: 0                      // mirrored into every tab
    signal changed(int id)

    Component.onCompleted: {
        _db = new _sql.QSqlDatabase("QSQLITE");
        _db.setDatabaseName("/var/lib/tickets/tickets.db");
        if (!_db.open()) throw new Error(_db.lastError().text);
        count = find("").length;
    }
    function find(filter) {
        var q = new _sql.QSqlQuery(_db), rows = [];
        q.prepare("SELECT id, title FROM ticket WHERE title LIKE ? ORDER BY id");
        q.addBindValue("%" + filter + "%");
        for (q.exec(); q.next(); ) rows.push({ id: q.value(0), title: q.value(1) });
        return rows;
    }
    function setTitle(user, id, title) {
        var q = new _sql.QSqlQuery(_db);
        q.prepare("UPDATE ticket SET title = ?, changed_by = ? WHERE id = ?");
        [title, user, id].forEach(v => q.addBindValue(v));
        if (!q.exec()) throw new Error(q.lastError().text);
        changed(id);
    }
}
```

```qml
// app.qml: one instance per tab
import QtQml
import Wui
import State

Page {
    id: page
    property var rows: []
    function reload() { tickets.find("").then(r => page.rows = r) }
    Component.onCompleted: reload()

    Tickets { id: tickets; onChanged: id => page.reload() }

    P { text: tickets.count + " tickets" }
    Ul { Repeater { model: page.rows; keyField: "id"; delegate: Li { text: modelData.title } } }
}
```

```bash
qorejs --serve-web app.qml --shared-state tickets.qml
```

One user saves, `changed` reaches every tab, and every tab asks for its rows again.

- **The module `State` has one type, named after the file**: `tickets.qml` gives `Tickets`. So name
  the file after its content. An `objectName` on the root wins over the file name.
- **What a tab sees**: properties with a plain value (number, text, bool), signals, and methods.
  Nothing with a leading `_`. A property with a list or an object is not passed on, and the server says
  so when it starts: let a method return it, and a signal tell that it has changed. A method gives a
  Promise; it may answer with an object or an array, or with a Promise of its own. A property is written with `set<Name>()`. Values are copies.
- **The [first paint](#first-paint) has the data.** Mirrored properties are in it, and what comes from
  methods the document calls while it starts, or while a `Route` of the requested path does. The page
  waits for them, also for a call that needs the answer of another, but at most 200 ms. What takes
  longer arrives when it is there. A document that calls nothing waits for nothing.
- **The browser never talks to the shared document**, only the tab's document on the server does. So
  the application says who is asking: `tickets.setTitle(page.principal, id, title)`. There are no
  roles in between.
- **It runs on the thread of all tabs.** A long query stops every one of them; give it to a
  `Worker` and answer with a Promise.
- **A change costs what the tabs do with it.** Give the signal the id of what has changed, so that a
  tab that does not show it can ignore it. On a PC, with 100 open tabs of the example below: nothing
  to do for those on another ticket; 0.07 s until all show it for those on this one; 0.27 s for those
  on a list of 100 rows, and the server answers nobody else meanwhile.
- The same pair of files also runs with `--device` (each tab has its own instance) and, over a
  network, with [`--serve-state` and `--remote-state`](../tui/15-device-state.md). `--device` and
  `--shared-state` exclude each other.

`import Device` is the older name of `import State`. Both give the same types and the same `Remote`.

The smallest one: `examples/wui/poll/`. A complete application of this kind, with users, rules about who may do what, an address for every
ticket and two people changing the same one: `examples/wui/tickets/`.

## Elements

The root is always `Page { title; stylesheets; principal; viewers; broadcast }`.
Its children are
HTML elements, one QML type per tag, named after the tag:

`Div`, `Span`, `P`, `H1`–`H6`, `Strong`, `Em`, `Small`, `Code`, `Pre`, `Kbd`, `Sub`, `Sup`, `Mark`, `Abbr`, `Time` (`dateTime`), `Blockquote` (`cite`), `Br`, `Hr`, `Section`, `Article`, `Header`, `Footer`, `Main`, `Nav`, `Aside`, `Figure`, `Figcaption`, `Ul`, `Ol`, `Li`, `Dl`, `Dt`, `Dd`, `Table`, `Caption`, `Thead`, `Tbody`, `Tfoot`, `Tr`, `Th`, `Td`, `A`, `Img`, `Label`, `Button`, `Form`, `Fieldset` (`disabled` for the whole group), `Legend`, `Input`, `Textarea`, `Select`, `Optgroup`, `Option`, `Datalist`, `Output`.

State the browser shows natively (§9.19a):

- `Details { open; onToggled: (open) => … }` + `Summary` — `open` is
  input-owned: the viewer opening it writes back, like an `Input`'s value.
- `Progress { value; max }` — leave `value` unset for the indeterminate bar.
- `Meter { value; min; max; low; high; optimum }` — coloured by the browser.
- `Datalist` is tied to an `Input` by DOM id: `Datalist { attrs: ({ id: "hosts" }) }`
  and `Input { attrs: ({ list: "hosts" }) }`.

**SVG.** `Svg` starts an SVG subtree; every element under it is created in
the SVG namespace — the typed `G`, `Path` (`d`), `Circle`, `Ellipse`, `Rect`,
`Line`, `Polyline`/`Polygon` (`points`), `Text` (`x`, `y`, `textAnchor`;
content is `text`), and any `Element { tag: "linearGradient" }`, `"defs"`,
`"use"`… (exact case). Children of a `foreignObject` are HTML again. Each
shape has `fill`, `stroke`, `strokeWidth`, `opacity`, `transform`; other
attributes go in `attrs` with their SVG names (`"stroke-dasharray"`).
`classes`, `css`, `visible`, events and hooks work as on HTML; `html` is
ignored on SVG. Prefer CSS classes for styling:

```qml
Svg {
    viewBox: "0 0 100 100"; classes: ["gauge"]
    Circle { cx: 50; cy: 50; r: 42; classes: ["track"] }
    Text { x: 50; y: 50; textAnchor: "middle"; text: load.toFixed(2) }
}
```

Beside the tags above: `Dialog`, the modal confirm (§9.15a):

```qml
Button { text: "Kill"; onClicked: killConfirm.showModal() }
Dialog {
    id: killConfirm
    onCancelled: …            // informational (Escape)
    onClosed: …               // the truth: Escape, cancel, close()
}
```

Modality is imperative — `showModal()`/`close()` are built-ins beside
`focus()` (the confirm that answers a click opens on the clicking viewer
only; there is deliberately no `open` property). A non-modal always-open
dialog is `Element { tag: "dialog"; attrs: ({ open: true }) }`.

…And `Element { tag: "canvas" }` (with a `hook`) for anything not on the
list (no `Audio`/`Video`/`Iframe` typed yet). `Repeater`
(lists), `Route` (pages), `Router` and `Viewport` are not elements; they are
described below. Non-element
children (`Timer`, `Connections`, `NetworkAccessManager`, …) nest anywhere, as in
Tui.

**Every element** has:

| Property | |
|---|---|
| `text` | a leading text node: rendered **before** the element's children, and only that node changes when it updates |
| `html` | [inline markup](#inline-markup-html), sanitized; rendered after `text` and before the children |
| `classes` | `["note", "big"]` becomes `class="note big"` |
| `visible` | `false` is an inline `display: none` (never `[hidden]`, which an author `display:` rule overrides). The subtree stays in the DOM |
| `css` | an inline-style map: `({ color: "red", gap: "1rem" })` |
| `attrs` | any other attribute: `({ id: "name", "aria-label": "…", "data-x": 1 })`. Reassign the whole map to change it |
| `title`, `tabIndex` | the HTML attributes |

…and the events `clicked()`, `doubleClicked()`, `keyPressed(key, modifiers)`,
`focused()`, `blurred()`.

Per-element properties are typed and use DOM property names (`htmlFor`,
`colSpan`, `readOnly`): `A.href`, `Img.src`/`alt`, `Button.disabled`, `Input`
(`type`, `value`, `checked`, `placeholder`, `name`, `disabled`, `readOnly`,
`min`/`max`/`step`, `maxLength`), `Textarea`, `Select`/`Option`. An
enum-valued attribute is a QML enum, not a string: `type: Input.Checkbox`.
`Option.value`, `tabIndex` and `maxLength` are `var`: left unset there is no
attribute, while `""` and `0` are real values. So `Option { value: ""; text:
"(none)" }` submits `""`, and `Option { text: "plain" }` submits `plain`, as in
HTML.

**Only handled events cost anything.** The browser listens only for events your
document has a handler for. A `Div` with no `onClicked` sends nothing when it is
clicked. A handled `click`, `submit` or Enter key also has its browser default
cancelled: a `Form { onSubmitted: … }` must not navigate away.

## Lists: `Repeater`

```qml
property var todos: []                 // [{ id, title, done }]

Ul {
    Repeater {
        model: page.todos
        keyField: "id"
        delegate: Li {
            classes: modelData.done ? ["completed"] : []
            text: modelData.title
        }
    }
}
```

The delegates take the `Repeater`'s place among its parent's children, so
static siblings can sit before and after it. A delegate reads `modelData` (the
array entry) and `index`. `model` is an array, or a number for a count.

**Set `keyField`.** State updates reassign the array (`todos =
todos.concat(x)`; a mutated array notifies nothing), so the `Repeater` receives
a new array on every change. `keyField` names the field that identifies a row
across arrays:

- A row that survives keeps its delegate, and the browser keeps its DOM node:
  focus, caret, scroll position, a running CSS transition, and any state you
  put on the delegate (`property bool editing`).
- A moved row is moved, a removed row is removed, and only a new row is
  created. Toggling one todo costs one property update on the wire.
- An entry that is the **same object** as before is not touched at all. So
  update with `map` and return the untouched entries as they are:
  `todos.map(t => t.id === id ? Object.assign({}, t, { done: true }) : t)`.
  V4 has no object spread, so `Object.assign` stands in for `{...t}`.

Without `keyField`, rows are matched by position. That is fine for a list that
only grows or shrinks at the end. A reorder or a mid-list insert then reuses
the wrong delegates, so the browser's per-row state ends up on the wrong row.
A key that appears twice is warned about once, and the last row with that key
wins.

A delegate may declare `required property var modelData` (or with the type of the
entries, `string`) / `required property int index` instead of reading the context names. Delegates belong to the
`Repeater`: `destroy()` on one is refused, so change the model instead.

## Routing

```qml
Router { id: router }                       // the URL as state: #/todo/7 -> path "/todo/7"

Nav {
    A { href: "#/";        text: "Home" }   // plain links: the browser navigates
    A { href: "#/todo/7";  text: "Todo 7" }
}
Route { path: "/";          delegate: Home {} }
Route { path: "/todo/:id";  delegate: Div { text: "todo " + params.id } }
Button { text: "Next"; onClicked: router.navigate("/todo/8") }
```

`Router` has `path` (without the query) and `query` (a map). Links, the back
and forward buttons, a reload and a pasted link all move it.
`navigate(path)` and `replace(path)` move it from the document, and `back()`
goes back. A page may do so while it is being built: `router.replace("/login")`
in a delegate's `Component.onCompleted` is a redirect, and that delegate is
never shown. `match("/todo/:id")` returns the captures, or `null` when the path
does not match. A final `*` captures the rest.

`path` and `params` are plain text; the address bar shows them percent-encoded.
A value put into a path is encoded by the document, so that a `/`, `?` or `#`
in it stays part of it: `navigate("/item/" + encodeURIComponent(id))`.
 A `Route` creates its delegate
only while its pattern matches, so a page the user is not on costs nothing. A
Route sits among its parent's children the way a `Repeater` does. Its
delegate reads the captures as `params`, and moving between two matching paths
(`/todo/1` to `/todo/2`) keeps the delegate and updates `params`. Routes are
independent of each other: if two match, both show.

The default is hash URLs (`#/todo/7`), which need nothing from the server.
`Router { mode: Router.Path }` uses real paths (`/todo/7`). The browser then
turns a plain same-origin link into a history entry instead of a page load, and
`--serve-web` answers a deep link with the shell. Either way, the browser's
location reaches the document before the first paint, so a deep link renders
the right page straight away. One `Router` per page.

Under `--broadcast`, a `Router` is shared by default: every viewer's click
moves every viewer. `Router { perViewer: true }` gives each viewer its own
location instead — one viewer watches the overview while another digs into
`/processes`. The document stays ONE document (shared state, shared chrome);
only the routes are per viewer: a route is instantiated while any viewer (or
the document) is on it, and each viewer's stream carries only the routes its
own location matches. It works with hash URLs and with real paths. A
server-side `router.navigate()` still moves everyone, `router.back()` inside an
event handler only the viewer who caused the event. A `Route` inside another
route's page follows the document's path, not the viewer's.
Effective only under `--broadcast` — ignored otherwise.

## Viewport

```qml
Viewport { id: vp }     // "narrow" up to 599px, "medium" up to 1023px, else "wide"
Aside { visible: vp.breakpoint === "wide"; … }
```

`Viewport` is for when the **tree** must differ by screen size: dropping a
sidebar, or showing cards instead of a table. If only the styling differs, use
an `@media` rule in your stylesheet, which costs nothing. `breakpoints` takes
your own list (`[{ name: "phone", media: "(max-width: 480px)" }, …]`), and
`breakpoint` is the name of the first one that matches, or else `fallback`.
The browser evaluates the media queries itself. It reports only when the
window crosses into another breakpoint, never on every resize step. One
`Viewport` per page.

## Inline markup: `html`

Prose is not tree structure. `P { html: "See the <a href=\"/docs\">docs</a>" }`
reads better than nested elements. The browser sanitizes the string before
building it:

- **Allowed tags:** inline formatting only (`b strong i em u s small mark code
  kbd sub sup br span abbr q cite del ins wbr a`). Allowed attributes: `class`,
  `title`, `lang`, `dir`, and an `a`'s `href` with an http(s), mailto, tel or
  relative target.
- **Removed:** `script`, `style` and similar elements are dropped with their
  content. Any other unknown tag is dropped and its text kept. Event-handler
  attributes and `javascript:` links are removed.
- **Never `innerHTML`.** The markup is parsed by the patcher and built one node
  at a time, so nothing in the string can run.

When the markup includes data, escape the data:
`html: "<b>" + escapeHtml(name) + "</b>"`. Otherwise a user named
`<i>x</i>` changes your formatting. The sanitizer still keeps it from running.

## Focus

`focus()` on any element moves the browser's keyboard focus there. It works from
`Component.onCompleted` too, since the call waits until the element reaches the
browser. TodoMVC uses it for the new-todo field and for the edit field a
double-click opens:

```qml
Label { text: modelData.title; onDoubleClicked: { row.editing = true; edit.focus() } }
```

## Client hooks

Some jobs only browser code can do: keep a log scrolled to the bottom, hand a
`<canvas>` to a chart library, use the clipboard. A **hook** is a named JS
object, registered in a script the page lists in `Page.scripts` (served from
`--web-root`), and attached to an element by name:

```qml
Page {
    scripts: ["hooks.js"]
    Ol {
        id: log
        hook: "tail"
        signal copied(var result)                  // what the hook may send back
        onCopied: (result) => page.toast = "copied " + result.chars
        Repeater { model: page.lines; keyField: "seq"; delegate: Li { text: modelData.text } }
    }
    Button { text: "Copy"; onClicked: log.push("copy") }
}
```

Any element can also name the scripts it needs itself — the twin of
`Element.styles`. Each src is loaded once, when first named, and never
removed (a script cannot be unloaded), so a component brings its own hooks
the same way it brings its own CSS:

```qml
CliView { scripts: ["_qore/mod/CliWeb/cli-hooks.js"] }
```

```js
// web/hooks.js
Wui.hook("tail", {
    mounted:   function () { this.el.scrollTop = this.el.scrollHeight; },
    updated:   function () { this.el.scrollTop = this.el.scrollHeight; },
    destroyed: function () {},
    received:  function (name, data) {
        var self = this, text = this.el.innerText;
        if (name === "copy") navigator.clipboard.writeText(text).then(function () {
            self.emit("copied", { chars: text.length });
        });
    }
});
```

Every node with that `hook` gets its own instance (`Object.create` of the
definition), with `this.el` (the DOM node) and `this.emit(signal, data)`:

| Callback | Runs when |
|---|---|
| `mounted()` | the node is in the DOM, with its children |
| `updated()` | its properties or children changed. Batched: once per animation frame, after the changes |
| `destroyed()` | the node left the DOM. A reconnect within the grace period keeps the page, so it does not count; a reload or a fresh instance does |
| `received(name, data)` | the document called `element.push(name, data)` |
| `resumed()` | the tab reconnected within the grace period and the page was patched in place. Whatever the hook emitted while the socket was down was lost, so a hook that reports browser state sends it again here |

The two directions are deliberately asymmetric:

- **Document → hook.** State goes through properties, usually `attrs` (`"data-points":
  JSON.stringify(samples)`), which the hook reads in `mounted()`/`updated()`.
  A reconnect, or a second viewer, then shows the same thing. `push(name, data)`
  is for *events* with no state behind them ("scroll to the latest", "copy").
  It reaches every browser showing the page right now. If no browser is
  connected, nobody gets it, and that includes pushes made while the document
  is being built. `push(name, data, page.actingViewer())` inside an event
  handler sends it to the browser that sent the event only (`actingViewer()`
  is 0 outside a handler, meaning everyone; `page.hasViewer(v)` says whether
  that browser is still attached, `page.hasViewer(v, element)` whether it is on
  a route that shows that element, and `page.viewersOf(element)` how many are).
  A push from an element that is in no page yet waits for it, 100 at most. A push from an element created on a live page (a new row's
  `Component.onCompleted`) arrives after that row's `mounted()`.
- **Hook → document.** `this.emit(name, data)` fires a signal that the document
  declared on that element: `signal picked(var point)`, with zero arguments or
  one `var`. The data is plain JSON (object keys arrive sorted). The device
  checks it like any event (see [Security](#security)). A hook cannot write a
  property, and it cannot fire a built-in signal (`clicked`), a property-change
  signal, or a signal with no handler.

A hook registered after its node arrived (its script was still loading)
mounts that node when `Wui.hook()` runs. An exception in a hook is logged to
the browser console; the page keeps working.

## Capability elements

A few browser APIs exist only on the viewer's side: the clipboard,
notifications, sound and position. **Capability elements** make them part of
the document. Each one is a hidden element whose client half ships with
`Wui` (`/_qore/mod/Wui/capabilities.js`, loaded on first use), so the app
writes no JavaScript:

```qml
Button {
    text: "Copy log"
    Clipboard {                                    // copies on its PARENT's click
        id: clip
        text: page.logText
        copyOnClick: true
        onCopied: (r) => page.toast = r.ok ? "copied" : "copy failed: " + r.reason
    }
}
Button {
    text: "Copy via the device"
    onClicked: clip.writeText(page.logText).then(
        (v) => page.toast = "copied " + v.chars,
        (e) => page.toast = "copy failed: " + e.reason)
}
```

| Element | Members |
|---|---|
| `Clipboard` | `text`, `copyOnClick`; `writeText(s)` → `{ chars }`; signal `copied(result)` |
| `Notification` | `title`, `body`, `tag`, `icon`, `requireInteraction`, `requestOnClick`; `show(options)` → `{ tag }` (options override the properties); signal `activated(notification)` when the user clicks it |
| `SoundEffect` | `source` (a URL relative to the page root, e.g. a file under `--web-root`), `volume`, `muted`, `loops` (`SoundEffect.Infinite`), read-only `playing`; `play()`, `stop()` |
| `PositionSource` | `active` (watches while true; `start()`/`stop()`), `updateInterval` (ms, at least), `preferredPositioningMethods` (satellite = high accuracy, the default); read-only `position` in Qt's shape — `coordinate { latitude, longitude, altitude, isValid, distanceTo(other) }`, `horizontalAccuracy`, `verticalAccuracy`, `speed`, `direction`, `timestamp` (unknown values are NaN), `valid`; `update(timeout)` → the new position |

```qml
Button {
    text: "enable alerts"
    Notification { id: alert; requestOnClick: true; tag: "alarm" }   // asks on this click
}
SoundEffect { id: beep; source: "alarm.wav" }
Timer {
    interval: 1000; repeat: true; running: true
    onTriggered: if (page.hot && !page.rang) {
        page.rang = true
        alert.show({ title: "Overheating", body: page.tempC + " °C" })
        beep.play()
    }
}
```

Every capability element has the same three read-only properties:

| Property | Values |
|---|---|
| `permission` | `"unknown"` (the browser cannot say), `"prompt"`, `"granted"`, `"denied"`, `"unavailable"` |
| `reason` | why it is not available or an action failed: `"insecure"`, `"unsupported"`, `"needs-gesture"`, `"not-focused"`, `"denied"`, `"hidden"`, `"disconnected"`, or the browser's error name |
| `available` | the browser has the API, can use it now, and is attached |

**Actions** are methods returning a Promise (`writeText(s)`). It resolves with
the browser's result and rejects with `{ ok: false, error, reason }`, at once
when no browser is attached. A call is never replayed after a reconnect.

**A click is required.** Browsers allow a clipboard write only within a fresh
click on a focused page. Chrome 156 included. Asking for notification
permission wants a click too (Firefox and Safari refuse otherwise; Chrome
blocks a site after a few unanswered questions), so a `show()` before any
grant fails with `"needs-gesture"` outside a click, without asking. Put the
`Notification` in a button with `requestOnClick: true`; once granted, `show()`
needs no click. On Android the site's notifications follow the phone's
settings: a site channel set to silent, or a Do Not Disturb schedule, shows
them only in the notification shade. Sound needs *some* earlier click on the page: a `SoundEffect`
unlocks itself on the first click anywhere, and until then reads
`"prompt"` and `play()` fails with `"needs-gesture"`. `copyOnClick` runs the write
inside the browser's own click handler on the element's parent, with `text`
already in the browser, so it works everywhere. The method form travels to
the device and back first. It works when the round trip ends inside the
click's activation window (Chrome: about 5 s, normally plenty on a LAN), and
fails with reason `"needs-gesture"` when it does not (a slow link, a busy
handler, Safari). Use the method form for actions without a click rule;
use the click-bound form for the clipboard.

**https is required** for the clipboard and notifications (sound works over
http). Browsers offer these APIs only in a secure context:
https, or a page on `localhost`. Over plain http to a device address every
element reports `"unavailable"` / `"insecure"`, and the host logs a warning
the first time a page uses one. Serve https with `QOREJS_TLS_CERT` +
`QOREJS_TLS_KEY` (`qorejs-ca` makes a private CA). A browser grants a
permission per origin (scheme + host + port): a grant on `https://192.168.1.20:4242`
does not carry over to `https://cm4.local:4242`.

**Disconnects.** While no browser is attached, `available` is false with
reason `"disconnected"`, and pending actions are rejected. A hidden page
(phone locked, tab in the background) reports `"hidden"` — except
`Notification` and `SoundEffect`, which are for a page nobody looks at and stay
available. State keeps its last value (`PositionSource.position` carries its
own `timestamp`: judge its age). After a reconnect the browser reports its state again. On a phone,
a background tab may lose its connection after a while; an alarm then reaches
it only when it comes back, and is not replayed.

**Broadcast.** Permissions belong to each browser, so on a `--broadcast` page
`permission` stays `"unknown"` and `available` only says whether any browser is
attached (`SoundEffect.playing` stays false). A click-bound action runs in the
browser that was clicked. A method action called inside an event handler goes
to the browser that sent the event: "Test alarm" rings only on the clicker.
Called anywhere else — a `Timer`, a device signal — it goes to every viewer,
resolves on the first success, and rejects only when every viewer failed. To
reach everyone from a button, call it via `Qt.callLater`. A **state** element
(`PositionSource`) is refused on a broadcast page: one position from several
phones means nothing, so it reads `"unavailable"` / `"broadcast"`, its actions
reject, no browser is asked, and the host logs one line.

The element is a hidden node in the tree (`display: none`), so its place
matters: inside a hidden panel (`visible: false` on an ancestor) it goes
quiet, and inside a `Route` it exists only for viewers on that route. Design:
`plans/020-wui.md` §9.12a. Examples: `examples/wui/capabilities.qml`,
`examples/wui/field-log.qml`, the dashboard's alarms.

## Terminal

`Terminal` is a terminal in the page. A Tui [`Screen`](../tui/README.md) draws on it, the same file that
runs in a real terminal:

```qml
// app.qml
import Wui

Page {
    Terminal { id: term; attrs: ({ "aria-label": "Processes" }) }
    Processes { ttyDevice: term.device }        // Processes.qml: import Tui, a Screen
}
```

For a page with nothing else on it, no page is needed: `qorejs --serve-web Processes.qml`
([In a browser](../tui/14-remote.md#in-a-browser)).

The screen goes into a file of its own: Tui and Wui both have a `Label`, a `Button` and a `Terminal`.
Its properties and signals are used as those of any other object, so the page and the screen can share
what they show (`examples/wui/terminal/`).

It also shows any other text with escape sequences, for example from a serial port:

```qml
Terminal { id: log; onTyped: (text) => serial.write(text) }
// … log.write(serial.readAll())
```

| Member | |
|---|---|
| `device` | for the `ttyDevice` of a `Screen`. The screen owns it from then on; after its end `device` is a new one |
| `columns`, `rows` | what fits in, as the browser measured it; 0 until then |
| `write(data)` | shows a string, an `ArrayBuffer` or a typed array (UTF-8). A bare `\n` ends a line |
| `typed(text)` | what the user typed or pasted, as a terminal sends it: `"\r"` for Enter, `"\x1b[A"` for the arrow up. Nothing is shown by itself |

**Size, font and colors** are set by CSS. As many cells as fit into the box are used, and a new size of the
box is a new size of the terminal. Without a stylesheet it is as wide as its parent and 24 lines high.

```css
qore-terminal { height: 100vh; font: 13px/16px monospace; --terminal-background: #000; }
```

The colors are `--terminal-foreground`, `--terminal-background` and `--terminal-0` to `--terminal-15`.

**Keyboard.** A terminal needs Tab for itself. Escape, Escape, Tab goes on to the next element of the page,
Escape, Escape, Shift+Tab to the one before; say so on a page that is used without a mouse.
`focus()` puts the keyboard into the terminal.

**Mouse.** It goes to a screen that asks for it (`mouseMode`), and with Shift it selects text all the same.
Without that it always selects text.

**After a reload or a lost connection** a `Screen` draws everything again, and the last 64 KB that
`write()` was given are shown again. A browser that is too slow for the output misses some of it and
then starts anew in the same way.

**Limits**

- It understands what Tui sends, and not all that programs for a terminal use: no scrollback, no scroll
  regions, no answers to requests. For a shell or `vim`, put Tui's own
  [`Terminal`](../tui/03-widgets.md#terminal) into a `Screen`, and that on this one. Whoever can open the
  page then has that shell: do it only behind a [login](../tui/15-device-state.md#browser-login).
- What is shown is only ever text. Titles, links and the clipboard sequences in it are ignored.
- One browser for each terminal: on a page with `--broadcast` it says that it is not shown.

## Forms: the two-way idiom

Bind the value down and write it back up. This is the same pair as QtQuick's
`text:` and `onTextChanged:`:

```qml
Input {
    value: page.draft                          // down
    onValueChanged: page.draft = value         // up
    onEnterPressed: (text) => { page.add(text); page.draft = "" }
}
```

Three rules make this behave over a network:

- **The browser owns the value while the user types.** Keystrokes reach the
  device debounced (150 ms); a checkbox or a `Select` change goes at once. Your
  own write is never echoed back, so a slow round trip cannot undo typing.
- **A deliberate change from the device wins.** `page.draft = ""` after a submit
  reaches the input even while it has focus, and discards any edit still in
  flight.
- **Read event payloads, not `value`.** The device's copy of an input lags by the
  debounce. `enterPressed(value)`, `escapePressed(value)`,
  `Input.changed(value, checked)`, `Textarea.changed(value)` and
  `Select.changed(value)` carry what the user actually submitted. There is
  one exception: before relaying ANY event, the browser sends every pending
  value first (an event's causes arrive before it). So inside any handler,
  the inputs' `value`s are current: `onBlurred: commit(edit.value)` works
  (`blurred` carries no payload), and so does a Save button that reads
  several fields: `onClicked: save(name.value, mtu.value)`.

Only what the user does is written back. A browser shows some values its own way (37
on a slider with `step: 10`, black for an empty `Input.Color`), and the document keeps
the one it has. A `Select` whose `value` matches no `Option` shows blank, not the
first option. Of a group of radio buttons (`Input.Radio`, one `name`) each has its own
`checked`: choosing one also writes `false` to the one it turns off.

Never reformat a value while it is being typed (an `onValueChanged` that writes
back something different). Every such write moves the caret.

## Styling

Use CSS. Put your stylesheets in `--web-root` and list them in
`Page { stylesheets: ["app.css"] }`. Bind `classes` to state for anything
dynamic. `css` is there for one-off values. `:hover`, `:focus` and transitions
belong in the stylesheet, never in a binding: a binding would cross the network
on every mouse move.

**A component can bring its own stylesheet.** Any element takes `styles: [...]`,
a list of stylesheet URLs it needs. The browser puts every live element's
`styles` in `<head>`, once each, in the order the elements first appear, and
**before** `Page.stylesheets`, so the app's own rules win on equal
specificity. A sheet leaves `<head>` when the last element naming it is gone.

That is how a QML module ships CSS with its markup. A module puts files in a
`web/` folder of its resources:

```cmake
qt_add_qml_module(mywidgets-module
    URI MyWidgets
    QML_FILES Gauge.qml
    RESOURCES web/gauge.css)
```

`qorejs --serve-web` serves that folder at `/_qore/mod/MyWidgets/` (a dotted
URI becomes a path: `My.Widgets` → `/_qore/mod/My/Widgets/`), and the
component names it:

```qml
Div { classes: ["gauge"]; styles: ["_qore/mod/MyWidgets/gauge.css"] }
```

Only the `web/` folder is served, never the module's QML. The host walks the
engine's QML import paths at startup — the compiled-in modules and any on-disk
one (a module under development, or a `QML_IMPORT_PATH` entry) — so a folder
is served whether or not the document imports its module. A page that wants
the component without its look sets `styles: []` on it. Write module CSS so
an app can retune it: scope every rule under the component's root class, and
take colours from custom properties the app can override (`CliWeb` uses
`--cliweb-*`).

## Security

Every frame a browser sends is treated as hostile. The device accepts only what
the rendered page could legitimately send:

1. the node exists in this connection's tree. A click on one that was just
   removed is dropped, one on a node that never existed is a refused frame;
2. the event is one the document handles on that node;
3. the node and its ancestors are visible, and it is not `disabled`, itself or
   by a `Fieldset` around it (controls in that one's first `Legend` stay
   enabled, as in HTML);
4. a write targets an input-owned property (`value`, `checked`) and nothing
   else. The value must be one the control could have: nothing for a `readOnly`
   field, the value of an enabled `Option` for a `Select`, at most `maxLength`
   characters. Others are dropped, and the browser shows the device's value again;
5. arguments have the declared count and types, and strings are capped at 64 KiB.
   A longer text in a field is dropped the same way;
6. at most 100 frames/s (bursts of 200). After 20 refused frames the device
   closes the connection, and ends the session without a grace period;
7. a [hook](#client-hooks)'s `emit` must come from a node that has a `hook`,
   and must name a signal the document declared on that element itself, with
   a handler and at most one `var` argument.

A reported location must be a string of at most 2 KiB on a page that has a
`Router`. A breakpoint must be an index into the `Viewport`'s list. In
broadcast mode, every viewer is checked and rate-limited on its own.

So `disabled: !page.confirmed` is enforced on the device, not just drawn. You
write no security code for this.

A session id resumes a session only for the same login. Sometimes a
connection presents the id of a session that still looks connected: either
the old socket died and the server has not noticed yet, or a duplicated tab
copied the id. The server pings the old socket to tell the two apart:
- **It answers:** the old tab is alive, and the newcomer gets its own fresh
  instance.
- **It stays silent:** the newcomer takes the session over. The old socket is
  closed with code 4002. If that tab comes back, it shows "continued in another
  window" and does not reconnect, so two tabs never pass a session back and
  forth.

**Who may connect** works as on `--serve-state`. With `QOREJS_REMOTE_TOKEN`,
`_TOKENS` or `_ACL` set, the browser logs in once and holds an HttpOnly session
cookie, and `Page.principal` names who it is. A foreign `Origin` is always
refused. Use `QOREJS_TLS_CERT`/`_KEY` (https) whenever a login is involved. See
[Browser login](../tui/15-device-state.md#browser-login). Behind Apache or nginx the web server can do
the login instead: see [Login by the web server](deploy.md#login-by-the-web-server).

## Testing

`tests/tui/test-wui-rung1.sh` runs the real `wui.js` inside qorejs against a fake
DOM and a fake window (`tests/tui/wui-dom-check.js`), plus a hostile raw
client. It covers:
- TodoMVC, driven through its own class names, including the edit-in-place
  test: a half-typed edit has to survive another row being toggled and
  removed;
- routing in both modes;
- resume and grace;
- broadcast;
- server-side first paint: the page's HTML, hydration in place, the socket
  resuming the rendered instance, reload-resume, a path-mode deep link with
  the remembered breakpoint, and each case that gets the empty page.

With `QOREJS_WEB_SMOKE=1` it also loads the fixture (server-rendered, then
reloaded), TodoMVC, a path-mode deep link and the dashboard in headless Chrome. `tests/tui/chrome-cdp.js` drives
Chrome over the DevTools protocol (shell helper `chrome-cdp.sh`, shared with
the rung 0 smoke) and waits for the page to open. It does not
use `--dump-dom`: that captures the page before the WebSocket round trips
complete.

The checks of the terminal (`test-wui-terminal.sh`), of a served `Screen` (`test-wui-screen.sh`) and of the
demo page (`test-wasm-site.sh`) use the keyboard and the mouse, and with `QOREJS_BROWSER=firefox` they do it
in Firefox. A new one gets its browser from `tests/tui/browser.sh`.

## Adding an element

Elements are generated. Add the element to `lib/wui/wui-schema.json`: its tag,
typed properties (with how each is applied in the browser), and events (with
what each carries). Then run `qorejs lib/wui/codegen.js`. The same table drives
the device-side whitelist and the browser patcher, so nothing else changes.
