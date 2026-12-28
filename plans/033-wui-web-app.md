# WUI as a web application — behind Apache/nginx, state in a database

Status: **DONE** except the subpath (§7, slice 6), which waits until somebody needs it. Decided
2026-12-27, see §8; slices 1 and 2 done 2026-12-27, slices 3 to 5 2026-12-28, see the status record.
Continues `plans/020-wui.md` (§3 option C, §9.6a, §9.9a, §9.13) and `plans/027-wui-local-home.md`
§2 ("the import is the seam").

## 1. Idea

Today WUI is "a device serves its own interface": `--serve-web` is the HTTP server, the login is a
device token, the data is the hardware next to it. The same architecture (one engine per tab on the
server, the browser draws) is what Phoenix LiveView and Blazor Server use for ordinary web
applications. This plan is what WUI lacks for that use: an internal tool, an admin panel or a
dashboard with users and a database, on a server, behind the web server that is already there.

Not a goal: big public sites. Every open tab costs an engine (§6), and a page that is only read
needs none.

## 2. Where the state lives

A classic web application keeps nothing between two requests: read the database, answer, forget.
WUI keeps an engine per tab. Both are sound when the state is divided by what its loss costs:

| State | Home | Lost when |
|---|---|---|
| truth: tickets, users, orders | database | never |
| where the user is: page, filter, selected id | URL (`Router`) | never, it can be bookmarked |
| UI: open dialog, half-typed text | the tab's engine | tab closed, away longer than `QOREJS_WEB_GRACE`, server restarted |

Rule for applications: **a restart of the server must cost a user no more than a half-typed form.**
What has to survive goes into the URL or the database.

## 3. Three ways to host

| | Web server does | The application runs | Verdict |
|---|---|---|---|
| **Reverse proxy** | TLS, host names, login (optional), static files; forwards the rest | `qorejs --serve-web`, a systemd service on `127.0.0.1` | **this plan** |
| Static files (WASM) | serves files | the engine in the browser (~8.4 MB), data over `--serve-state` | exists, 027; for offline and latency-critical use |
| CGI / one engine per request | starts a process per request | gone after the page | rejected: no live updates, no handlers, so nothing of WUI is left but a template language |

## 4. What works today, what does not

As it was before slice 1, checked on 2026-12-27 with `curl`, sending what a proxy would send.

| | Today | Source |
|---|---|---|
| Page for `Host: app.example.com` | rendered, with `QOREJS_ALLOW_ORIGIN=https://app.example.com`; another host name gets the empty shell | run |
| WebSocket from the site's own origin / a foreign one | 101 / 403 | run |
| First paint for many users | **broken**: behind a proxy every client is `127.0.0.1`, so all share the limit of 4 unclaimed renders per peer. The 5th page request got the empty shell | run |
| Login cookie behind a TLS proxy | **no `Secure`**: it follows the scheme of qorejs' own listener, which is plain http there | read, `webSessions.setListener` |
| Warning about capability elements | looks at the same scheme; silent on `127.0.0.1`, wrong on any other plain http address behind https | read, `checkCapabilities` |
| `https://example.com/tickets/` | **broken**: `<base href="/">`, `/wui`, `/_qore/…` are absolute | read |
| One shared state for all tabs | **missing**: `--device` makes one instance per engine | documented |
| Rows fetched with a method call in the first paint | **missing**: the page is rendered before the Promise settles. A mirrored property was in the HTML, a row from a method call was not | run |
| Users | tokens from the environment or an ACL file, no accounts | documented |
| Database | `QSQLITE` here; other drivers are Qt plugins (Debian: `libqt6sql6-psql`), never tried with `Qore.Sql` | run |

## 5. Design

### 5.1 Behind a proxy

**`QOREJS_PUBLIC_URL=https://app.example.com`** — the address users see. One value instead of
several that have to agree:

- its origin counts as listed on `QOREJS_ALLOW_ORIGIN` (so also for `trustedHost`);
- `https` sets `Secure` on every cookie and silences the capability warning;
- it is the address the start message and the QR code show;
- with it set, a listener that is not on loopback gets a warning: whoever reaches it goes around
  the proxy. (The default address is `0.0.0.0:4242`.)

**`QOREJS_TRUSTED_PROXY=127.0.0.1,::1`** — peers whose `X-Forwarded-For` is believed. The client is
the right-most entry that is not itself a trusted proxy; anything left of it is the client's own
claim. From any other peer the header is ignored. The result replaces `remoteAddress` /
`peerAddress()` in the render budget and in the log. Unset means today's behaviour.

The scheme is not taken from `X-Forwarded-Proto`: the public URL already says it, and cannot be
forged by a request.

**Subpath** (`…/tickets/`) is a slice of its own (§7, slice 6): besides the three absolute URLs it
touches `Router.Path` in both directions and every `A { href: "/…" }` in both HTML writers
(`wui-html.cpp`, `wui.js`). Until then a public URL with a path is refused at the start. A host
name per application is the normal case and needs none of it.

### 5.2 Shared state: one instance for all tabs

The application is a pair, as in 027 §2, only that the lower half is a database and not a device:

```qml
// tickets.qml — ONE instance per server; the only file that knows SQL
import QtQml
import Qore.Sql

QtObject {
    signal changed(string what, var id)
    function find(filter) { /* SELECT … */ return rows }
    function setTitle(user, id, title) { /* UPDATE … */ changed("ticket", id) }
}
```
```qml
// app.qml — one instance per tab
import QtQml
import Wui
import State

Page {
    id: page
    property string filter: ""
    property var rows: []
    function reload() { tickets.find(filter).then(r => page.rows = r) }
    onFilterChanged: reload()
    Component.onCompleted: reload()

    Tickets { id: tickets; onChanged: (what, id) => page.reload() }

    Input { value: page.filter; onValueChanged: page.filter = value }
    Ul { Repeater { model: page.rows; keyField: "id"; delegate: Li { text: modelData.title } } }
}
```

One user saves, `changed` reaches every tab, every tab shows it. `--shared-state tickets.qml` starts
it. "Shared", because every tab has state of its own too (§2). `--device` stays what it is, one
instance per tab; giving both is an error. The generated module is the same in all homes, so the same
pair still runs per tab, over `--remote-state`, or in the browser.

**`import State`** is the name of the generated module from now on, as in `--serve-state` and
`--remote-state`: it fits a database as well as hardware. **`import Device` stays as an alias**, a
second `qmldir` that names the files of the first:

- checked with two modules written by hand: a type is the same type under both names, and `Remote` is
  one singleton. The same with the mounted files of `__qoreMountFiles` (slice 2);
- no document that says `import Device` has to change (about 40 in the tree). The tests that look at
  the generated files or at `proxy.MODULE` do: `test-rung5-authz.sh`, `test-rung5-hostile.sh`,
  `test-qrc-require.js`;
- `docs/` say `State` and mention the alias. `examples/device/` keep `import Device`, where it reads
  right, and so keep the alias tested.

The type is named after the file (or its `objectName`), so **name the file after its content**:
`tickets.qml`, not `state.qml`. A type `State` works in WUI and TUI documents, but QtQuick has one
too, and with both imported the last import wins without a word (checked). That would meet a native
client (`plans/028-wui-native-client.md`).

**How.** The shared document lives in the host's engine. A `QJSValue` must not cross engines (the
hard rule in `session.h`), so a tab cannot hold the object itself. It gets one end of a
**`LocalLink`**: a small C++ pair of objects with the shape of a WebSocket (`send(text)`, `message`,
`closed`) and no socket between, as `WuiInPageChannel` is for wasm. The session engine already works
with a host object of that shape: `Page.channel`. Over it runs the state seam's protocol as it is
(`iface`, `prop`, `sig`, `call`, `ret`, `set`). The peer handling for that exists in
`serve-state-host.js` (fan-out, one exit per peer, provenance of a write, values without a JSON
form) and moves to a file both hosts use.

The link hands over the dump at once, not a turn later, so mirrored properties are in the first
paint as they are today.

**Who is asking.** The browser never talks to the shared state, only to its own document, and that
runs on the server. So the application passes the user itself: `tickets.setTitle(page.principal, id,
title)`. No roles between tab and shared state in this home. This does NOT hold where the
application runs in the browser (WASM): there the state host has to check the caller, by
`QOREJS_REMOTE_ACL`.

**Many tabs, one signal.** `changed()` without arguments makes every tab query again. Hence the
arguments: a tab that does not show the row ignores it. Slice 5 measures the fan-out.

### 5.3 First paint with data

A route handler may return a Promise, so the page request can wait. The host holds the other end of
the link and sees the calls in flight. It renders when none is left (looked at again one turn after
the last answer, since a `.then()` may ask for more), at the latest after 200 ms with what is there.
The rest arrives over the socket, as today. Only for `--shared-state`; a document without calls
waits for nothing.

### 5.4 Users

Accounts are not the framework's business (020 §9.9a), and the web server already knows how:
OpenID Connect, LDAP, Kerberos. **`QOREJS_PROXY_USER_HEADER=X-Remote-User`** makes the name it found
the `Page.principal`:

- only from a peer in `QOREJS_TRUSTED_PROXY`; without that setting the start fails;
- a request without the header is refused, never anonymous;
- the `Origin` check stays: the proxy's login is a cookie too, and rides on a foreign page's
  WebSocket just the same;
- the proxy must SET the header, not pass on what the client sent. The docs show it, and the test
  sends a forged one through the proxy;
- any local process can reach a loopback port and claim to be anyone. On a machine with other users,
  listen on a Unix socket with file permissions (`QAbstractHttpServer::bind(QLocalServer*)` is in
  the Qt 6.8 headers; not bound yet). Without it the docs must say so.

The token login stays for those without such a proxy.

### 5.5 Database

SQLite is enough for one server and is the default advice. Queries are synchronous, on the thread of
every tab: 100k rows without an index took 16 ms (020 §9.6a), which is fine. A database on another
machine is not: when it hangs, every tab hangs, for as long as the connect timeout. The way out is
the shared state in **a process of its own** (`--shared-state ws://127.0.0.1:4243`, a `--serve-state`
host): then only the callers' Promises wait. It also is what lets several web processes share
one state. Later, when something needs it (§9); the application does not change for it.

## 6. Capacity

Measured on 2026-12-27 (development PC, x86-64, RelWithDebInfo, 100 sessions without sockets):

| Document | Memory per session | Time to load |
|---|---|---|
| `hello.qml`, `todo.qml` | 1.4–1.5 MB | 4 ms |
| `dashboard.qml` | 2.1 MB | 7 ms |

So some hundred open tabs are easy, 1000 are about 2 GB, and all share one core. Events are not the
limit (7–20k/s, 020 §9.6a). `QOREJS_MAX_SESSIONS` is 16 by default, a number for a board: a web
application must raise it.

Apache holds a worker thread per open WebSocket (measured, 2.4.72, event MPM): with
`MaxRequestWorkers 5`, 5 of 8 sockets opened and no page was served any more. So that setting caps the
tabs, for all its sites, before qorejs does. One worker of nginx carried all 8.

One change with N tabs of `examples/wui/tickets/` open (measured on 2026-12-28, same PC, 100 open
tickets, a comment on ticket 1 once a second, `tests/tui/wui-fanout-probe.sh`):

| All tabs on | 25 tabs: last one shows it | 100 tabs | Server CPU per change, 100 tabs |
|---|---|---|---|
| the list (100 rows, all asked for again) | 71 ms | 264 ms | 284 ms |
| ticket 1 | 20 ms | 73 ms | 72 ms |
| another ticket (id ignored) | nothing sent | nothing sent | 6 ms |

So a tab on the list costs 2.7 ms per change, and 100 of them allow three to four changes a second
before the one core is full. The tabs get it at the same moment, since the server first works through
all engines and then writes; until then it answers nobody. The query is the smaller part (0.9 ms):
remembering its answer for all tabs saved 13 %. The rest is each engine updating the rows. An
application that needs more shows fewer rows, or waits a moment and asks once for several changes.

## 7. Slices

1. **Behind a proxy.** `QOREJS_PUBLIC_URL` (without a path), `QOREJS_TRUSTED_PROXY`. Test: a small
   forwarding proxy written in qorejs (adds and forges headers, no fixed port), six clients with
   different addresses all get a rendered page, `Secure` is on the cookie, a header from an untrusted
   peer is ignored. By hand, once: real Apache and nginx.
   Docs: `docs/wui/deploy.md` with Apache, nginx and a systemd unit (draft in §10).
2. **`--shared-state` and `import State`.** The module name and its alias first; then the peer
   handling out of `serve-state-host.js`, its tests unchanged; then `LocalLink` and the relay. Test:
   two tabs, a write in one shows in the other; one instance of the shared document; a closed tab
   leaves no peer behind; `import State` and `import Device` in one document give one `Remote`.
3. **First paint waits** (§5.3). Test: a row from a method call is in the HTML; a call that never
   answers costs 200 ms.
4. **`QOREJS_PROXY_USER_HEADER`** (§5.4). Test: forged, missing and foreign-origin requests.
5. **Example and measurement.** `examples/wui/tickets/` (SQLite, users, `Router.Path`, live
   updates), listed in `examples/README.md`. Fan-out of one `changed` to 100 tabs.
6. **Subpath**, when somebody needs it.

1 is useful alone, also for a device behind a gateway. 2 is what makes it a web application, and
helps devices: exclusive hardware no longer forces `--broadcast`.

## 8. Decisions (2026-12-27)

| # | Question | Decided |
|---|---|---|
| D1 | Home of web applications | reverse proxy. WASM stays 027, CGI rejected |
| D2 | One public URL, or separate settings for origin, scheme, path | one, `QOREJS_PUBLIC_URL` |
| D3 | Believe `X-Forwarded-For` from loopback without a setting? | no, the proxy is named in `QOREJS_TRUSTED_PROXY`: any local process could send the header |
| D4 | How to ask for one instance for all tabs | new option `--shared-state <doc.qml>`. `--device` keeps its documented per-tab state |
| D5 | Name of the generated module | `State`, with `Device` as an alias |
| D6 | Where the shared state runs | in the web process first: one service to run, and the user's name is at hand. Its own process later, same option with an address |
| D7 | Subpath in slice 1 | no, slice 6; a host name per application until then |

## 9. Later, not planned

- Shared state in its own process, PostgreSQL/MariaDB (§5.5).
- Several web processes behind a balancer: the page request and its socket must reach the same one
  (sticky sessions), `QOREJS_WEB_SECRET` must be common to all, and the shared state must be its
  own process.
- Restart without the outage veil.
- Limiting login attempts (021 §7, deferred there) becomes more pressing on the open internet.
  Until then the advice is the proxy's login.

## 10. Deployment page

`docs/wui/deploy.md`: Apache, nginx, systemd.

## Status record

**Slice 1, 2026-12-27.** `QOREJS_PUBLIC_URL` and `QOREJS_TRUSTED_PROXY`, for `--serve-web` and
`--serve-state` (`app/qorejs/remote-shared.js`, "behind a web server"). Tests:
`tests/tui/test-wui-proxy.sh` with its own forwarding proxy, `tests/test-remote-shared.js`.

By hand, with the Debian packages of Apache 2.4.72 and nginx 1.26.3 unpacked in a scratch folder, TLS
with a self-signed certificate, and headless Chrome: first paint, click, reload with the state kept,
secure context, foreign origin, forged `X-Forwarded-For`. Both passed. Found on the way:

- **A refused WebSocket never ended.** Qt writes `HTTP/1.1 403 reason` without a length and leaves the
  connection open. A browser does not mind; nginx waits for the rest until `proxy_read_timeout` and
  tells the browser nothing, so the login form would have come after minutes. The connection now ends
  behind the refusal (`HttpConnection::refusedUpgrade()`).
- Apache: `Timeout`, not `ProxyTimeout`, ends a quiet WebSocket.
- A repeated `X-Forwarded-For` header reaches a route handler as the last line only and a socket's
  `requestHeaders()` joined. Both keep the right-most entry, the only one that is believed.

**Slice 2, 2026-12-27.** `--shared-state <doc.qml>` and `import State`, with `Device` as a second
`qmldir` that names the files of the first. As designed in §5.2; what the design left open:

- **How a tab's relay gets its link.** The relay is a singleton and sees no property of the page, so
  the session engine has it as a global: `Session.setGlobal(name, value)`, new and public. There is no
  third relay: `device-remote.qml` finds the global, adopts the link as it would a WebSocket, and does
  not ping it.
- **The dump at once.** `LocalLink` delivers from the event loop, as a socket does, so no engine is
  called in the middle of something. Except what the host sends while the tab opens the link: `open()`
  returns that.
- The served half of the seam is `app/qorejs/state-publisher.js`, for both hosts. Roles, identity and
  the log channel stayed in `serve-state-host.js`; its tests pass unchanged, except for the folder
  name of the dumped module.
- A shared document is loaded where it lies, so it may import files beside it. A `--device` document
  still cannot.

Tests: `tests/tui/test-wui-shared-state.sh` (two tabs, first paint, a closed tab, `--broadcast`,
startup errors), `test-device-codegen.js` (both names in one document), `test-session-seam.js`
(`setGlobal`). By hand: the example of `docs/wui/README.md` with an SQLite file and two tabs of
headless Chrome; a click in one shows in the other and is in the file.

**Slice 3, 2026-12-28.** A page waits for the calls to the shared state, as in §5.3
(`whenAnswered()` in `serve-web-host.js`). What the design left open:

- **It renders twice when something was asked.** The first time brings the document to the requested
  path, and only then does the `Route` there ask for its rows. The second time leaves the document
  where it is by then: it may have gone elsewhere because of an answer. A document that asked for
  nothing is rendered once.
- **"One turn after the last answer" is not enough.** The answer takes a turn to the tab's engine, and
  each `.then()` in a chain another one. It is done after 10 turns of the event loop without a call or
  an answer; the test's chain needs 3. Turns and not milliseconds, because on a busy server the
  answers get slower as well.
- `state-publisher.js` counts calls and answers per peer.
- The instance may end during the wait (a reload, when the old page's socket closes and there is no
  grace period). The page then has what the first render gave, as before this slice.
- Only the shared state counts. A request of the document's own, or a call to a `--device` document,
  is not waited for.

Tests: `tests/tui/test-wui-shared-state.sh` with `fixtures/wui-first-paint.qml`.

**Slice 4, 2026-12-28.** `QOREJS_PROXY_USER_HEADER`, for `--serve-web` (`proxyLogins()` in
`remote-shared.js`). As in §5.4; what the design left open:

- **It replaces the token login.** Both set is an error at the start: two ways in, of which one is
  forgotten, are worse than one. `--serve-state` does not start with it either, since whoever sets it
  believes that there is a login.
- **A header sent twice.** A route handler saw only the last copy, a socket both. A web server that
  adds its header beside the visitor's would have given one of them the visitor's name. `req.headers`
  now joins the copies, and a name with a comma is refused.
- Also refused: `(null)`, which Apache makes of a variable that is not set; what is not UTF-8;
  control characters.
- **A login that ends while a tab is open.** The web server answers the tab's question
  (`/_qore/session`) with 401, with a form, or with a redirect to another address, which an
  `XMLHttpRequest` cannot tell from a server that is down: the tab would have said "reconnecting" for
  ever. In this mode `wui.js` asks once more with `fetch()` and says that a reload is needed.
- The cookie of the token login is `SameSite=Strict`, so a foreign page could not frame an application
  with its user logged in. The web server's login may allow it: `frame-ancestors` in the docs.
- Open, as §5.4 says: any local process can connect to the port and claim to be anyone. A Unix socket
  with permissions would end that. The docs warn.

Tests: `tests/tui/test-wui-proxy.sh`, `tests/test-remote-shared.js`, `tests/test-wui-client.js`. By hand
with Apache 2.4.72 and nginx 1.26.3: Basic login, a made-up name, a foreign page, a name with an umlaut,
in curl and headless Chrome; and with nginx a cookie login that ends in all four ways. Not tried: a
real OpenID Connect module, Kerberos, other browsers.

**Slice 5, 2026-12-28.** `examples/wui/tickets/` and the measurement (§6).

- Rules are in `tickets.qml` and not in the buttons: only the author changes a ticket, and nobody
  without a name writes. Buttons only follow them.
- Two people changing one ticket: `edit()` takes the version the user began with and refuses an older
  one. The first idea, the later one wins, loses work without a word.
- The filter is in the address through `Router.replace()`, so that Back does not go letter by letter.
- **Found by it:** an empty string out of `JSON.parse()` is a null `QString`, and `Qore.Sql` bound it as
  `NULL`. Every call from a tab goes through JSON, so the list without a search was empty. Fixed in the
  binding.

Tests: `tests/tui/test-wui-tickets.sh` (three tabs of two users on the fake DOM, then a new server with
the same file), `tests/test-qsqlquery-extra.js` (empty text). By hand: headless Chrome, light, dark
and narrow. Not tried: more than 100 tabs; a slow machine.
