# CliWeb — a web admin page from a command tree

`import CliWeb` turns a [`lib/cli.js` command tree](../qorejs/15-cli.md) into a web admin page. You
declare the tree once (nodes, schemas, backends, custom verbs), and the same
core runs as a line CLI (`cli.runTui`), a terminal view (`cli.runView`) and,
through `CliView`, a browser page served by `qorejs --serve-web`. The page has
no code of its own for any node: tables, forms, validation errors, remove,
verbs and export all come from the tree.

```qml
import QtQml
import Wui
import CliWeb

Page {
    id: page
    title: "box admin"
    stylesheets: ["app.css"]        // your page; CliView brings its own CSS
    Router { id: router }

    property var core: null
    Component.onCompleted: {
        var dir = String(Qt.resolvedUrl(".")).replace("file://", "")
        var cli = require(dir + "../../lib/cli.js")
        page.core = require(dir + "admin-tree.js").build(cli, { /* backends */ })
    }

    CliView {
        core: page.core
        path: router.path
        readOnly: page.principal === "viewer"
        pollMs: 2000
    }
}
```

```bash
qorejs --serve-web examples/wui/cli-admin.qml --web-root examples/wui/web
# http://<device>:4242/#/config/user
```

The full example is `examples/wui/cli-admin.qml`. Its tree
(`examples/wui/admin-tree.js`) mixes every backend kind: live `/proc` nodes,
a SQLite table (rows in memory where the `Sql` plugin is not installed) and a
QObject singleton. `examples/cli-admin.js` runs the same tree in a terminal. The
page is also at <https://denis-berger.github.io/qorejs/#cli-admin>, to try and to
change without an installation.

## What you get

| Tree | Page |
|---|---|
| container | a nav link, and a page listing its children |
| resource | a table of `print`'s rows, `add`, and per-row `edit` / `remove` |
| singleton | a one-row table and `edit` |
| schema field | a form widget: string → text box, int/float → number box, bool → checkbox, enum → dropdown; `readOnly` → shown greyed out, never sent |
| custom verb | a button. A verb whose `params` is a schema gets a form; a free-form verb takes the args line next to the buttons |
| `?` help | the node's help text in a side pane |
| `export` | the node's replay script in the output pane |

**The cli path is the URL.** Nav links are plain `<a href="#/net/interface">`,
so deep links, bookmarks, reload and back/forward all work. `CliView` never
navigates: it renders `path`, which you bind from your `Router`. Set
`linkPrefix: ""` with `Router { mode: Router.Path }` for real paths.

**Writes name rows by id.** A row's `edit` and `remove` send the id of the row
you saw, never its position, so a list that changed under you (another tab, a
poll, a push) cannot make a click hit the neighbour. `remove` asks for an
inline confirm, and the confirm survives the list being re-read.

**Only changed fields are sent.** `edit` pre-fills the form and submits only the
fields you changed. Re-sending the whole row would overwrite a value someone
else changed while the form was open. `add` skips empty fields, so schema
defaults and `required` apply. Validation errors show under their field.

**Live.** Three sources keep the page current: a backend that pushes (`cli.qobject`
— a property's NOTIFY signal reaches every open view), a re-read after the
page's own writes, and `pollMs` for backends that cannot push (array, SQL,
live). A re-read that finds nothing changed costs no network traffic.

## API

| Property | Default | |
|---|---|---|
| `core` | `null` | the tree (`cli.tree(...)`), built by the document |
| `path` | `"/"` | the node to show; bind it to `router.path` |
| `linkPrefix` | `"#"` | `"#"` for hash routing, `""` for `Router.Path` |
| `readOnly` | `false` | leave out every write control (see below) |
| `verbs` | `"all"` | custom verbs to offer: `"all"`, `"none"` or a list of names |
| `pollMs` | `0` | re-read interval for backends that cannot push; 0 = off |

## Typed custom verbs

`cli.verb(name, run, params, help)` takes a schema as `params` (the same field
bag a node's `schema:` takes). The core then validates, converts and fills in
defaults before `run` sees `opts.params`, on every front-end:

```js
cli.verb("restart", function (node, opts) {
    return "restarting " + opts.params.service + " in " + opts.params.delay + "s";
}, {
    service: { type: "enum", values: ["network", "ntp"], required: true },
    delay:   { type: "int", min: 0, max: 60, default: 0 }
}, "restart a service")
```

On the page that is a button that opens a form. At the line prompt it is
`restart service=ntp delay=5`, with the same error messages. An array `params`
(e.g. `[]`) keeps the free-form behaviour: `run` reads `opts.args` itself.

## Who may change things

**The browser can only reach the model.** `CliView` calls `core.exec(path,
verb, opts)`, never the line grammar. So the CLI's `js` verb (it evaluates
JavaScript on the device) and `import` (it replays lines through the grammar)
cannot be reached from a browser, whatever a client sends.

**`readOnly` is enforced by absence.** The page's DOM is a tree on the server,
and a browser can only fire events on elements that exist there. With
`readOnly: true` the add/edit/remove/verb/export controls are never created,
so a hostile client has nothing to click. Tie it to the login:

```bash
QOREJS_REMOTE_TOKENS="admin:<secret>,viewer:<secret2>" qorejs --serve-web cli-admin.qml
```

and `readOnly: page.principal === "viewer"` (see
[browser login](../tui/15-device-state.md#browser-login)).

**A backend can say what it supports.** A backend may carry `caps: {add,
update, remove}`; a `false` entry means the page leaves those controls out.
`cli.live` declares `add` and `remove` false, and `update` false unless you
passed `opts.update`. This is only a hint: the backend's own refusal is still
the enforcement.

## Sessions

Each browser tab gets its own instance of the document, so each tab builds its
own core. What is shared depends on the backends: `/proc`, a SQLite file or a
real device object are the same truth for every tab, while a `cli.array` or a
QtObject declared in the document is per tab.

Under `--broadcast` there is one document, one core and **one navigation**:
when any viewer follows a link, every viewer moves to that node. Use it for a
shared screen, not for independent admins.

## Styling

`CliView` brings its own stylesheet: `lib/cli-web/web/cli.css`, embedded in
the plugin and served by `--serve-web` at `/_qore/mod/CliWeb/cli.css` (see
[Styling](README.md#styling)). It handles light and dark mode and a phone
layout, and every rule is scoped under `.cliweb`, so it doesn't touch the rest
of your page. Your page needs no CSS for the view itself.

- **Retune it** by overriding its custom properties in your own stylesheet,
  which loads after it: `:root { --cliweb-accent: #b0006d; }`. The full list is
  at the top of `cli.css` (`--cliweb-bg`, `-panel`, `-ink`, `-muted`, `-line`,
  `-accent`, `-on`, `-off`, `-bad`, `-mono`).
- **Restyle it** through its stable class names (all prefixed `cliweb-`:
  `cliweb-nav`, `cliweb-table`, `cliweb-form`, `cliweb-field`,
  `cliweb-output`, …; bool cells carry `on`/`off`, an invalid field `invalid`,
  a row awaiting remove `confirming`).
- **Replace it** with `CliView { styles: [] }` and your own sheet.

## Limits

- The help pane shows the line CLI's help, which also lists `js` and `import`
  (not offered on the page).
- A custom verb that returns a promise shows "…", then its result, unless something
  else was shown since. One that goes on answering (rtt-cli's `tap`) shows only its first
  answer; streaming into the output pane is not built.
- With an installed qorejs the document takes the core from
  `require("qorejs/cli")`; the examples load `lib/cli.js` of the source tree.
