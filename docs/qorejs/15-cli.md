# Command trees: `qorejs/cli`

`require("qorejs/cli")` makes a command line for a tool or a device out of one
declaration: a tree of nodes with fields, rows and verbs, in the way of the
RouterOS shell. The same tree runs as a line CLI, as a fullscreen view and as a
[web page](../wui/cli-web.md).

```js
var cli = require("qorejs/cli");        // in the source tree: require("../lib/cli")

var tree = cli.tree({
    interface: cli.resource({
        schema: {
            name:    { type: "string", required: true },
            type:    ["ethernet", "wireless"],
            mtu:     { type: "int", min: 68, max: 9000, default: 1500 },
            running: { type: "bool", readOnly: true }
        },
        backend: cli.array([{ name: "eth0", type: "ethernet", mtu: 1500, running: true }])
    }),
    system: {
        identity: cli.singleton({ schema: { name: "string" } })
    }
});

cli.runTui(tree);                       // the line CLI, until Ctrl-D
```

```
[cli] /> /interface add name="My port" type=ethernet
[cli] /> interface
[cli] /interface> print where type=ethernet
[cli] /interface> set 1 mtu=9000
[cli] /interface> ?
```

`examples/cli-*.js` and `examples/rtt-cli.js` are complete tools.

## The tree

| Declaration | Node | Built-in verbs |
|---|---|---|
| a plain object, `cli.container({children, verbs})` | a folder of other nodes | `print` |
| `cli.resource({schema, backend, verbs, nameField})` | rows | `print` `find` `add` `set` `remove` |
| `cli.singleton({schema, backend, verbs})` | one row | `print` `set` |

`js`, `export`, `import` and `?` work everywhere. `nameField` (default `name`) is the
field that `set` and `remove` know a row by.

**A field** is a type (`"string"`, `"int"`, `"float"`, `"bool"`), an array of
values (an enum), or `{ type, values, required, readOnly, default, min, max,
validate }`. `validate(value)` returns `true` or the message. A default value is
checked like any other when the tree is built.

**A verb** of your own is `cli.verb(name, run, params, help)`:

```js
cli.verb("restart", function (node, opts) { return "restarting " + opts.params.service; },
         { service: { type: "enum", values: ["ntp", "network"], required: true } }, "restart a service")
```

`run` returns text, or `{ ok: false, errors: [{ msg }] }`, or a promise of one of them if
it takes a while: the prompt stays usable, and the text or the failure is shown when the
verb is done. What it throws is shown as
an error. With a schema for `params`, `opts.params` is checked and complete. With an
array (`[]`) the verb is free-form: it gets `opts.args`, the words after it,
`opts.rawArgs`, the same as they were typed, and in `opts.params` those with a `=`.
`import`, `js` and the names of child nodes cannot be used for a verb.

## Backends

| | |
|---|---|
| `cli.array(rows)` | rows in memory |
| `cli.sql(db, table, {key})` | a table of a `QSqlDatabase`; `key` is its primary key (default `id`). `set` and `remove` with several rows change all of them or none |
| `cli.qobject(object)` | the properties of a Qt object, always as they are now; the schema comes from the object |
| `cli.live(read, {key, schema, update})` | what `read()` returns each time; read-only unless there is an `update(id, patch)` |

Your own backend is an object with `list()`, `get(id)`, `add(props)`, `update(id,
patch)` and `remove(id)`, each row with an `id`. Optional: `schema()`, `caps`,
`onChanged(callback)`, which returns a function to stop, and `begin()`, which returns
`{ commit(), rollback() }` or `null`.

## Typing commands

- **Paths**: `/ip/firewall`, `ip/firewall`, `ip firewall`, `..`. A path alone goes there,
  with a verb behind it the command runs there. `/ip/firewall/print` is fine too.
- **Values with blanks** go in quotes: `name="My Host"`. In quotes `\"`, `\\`, `\n`, `\r`,
  `\t` and `\uXXXX` stand for a character. A quote elsewhere in a word is a character.
- **Rows** for `set` and `remove`: a name, or numbers from the last `print` or `find` of
  this node, from 0: `3`, `0,2`, `2-5`. In quotes it is always a name: `remove "42"`.
- **`where`**: `print where up=yes type=ethernet`. All have to match, `field=` finds rows
  without a value.
- **`print detail`** shows a line per field.
- **A word that has no meaning is an error**, and so is a number with something behind it.
- **`js <code>`** runs JavaScript, `js` alone switches to it until `.exit`.
- **Keys**: Tab completes, Up and Down recall, Ctrl-C drops the line or, on an empty
  one, ends the session, as Ctrl-D does.

`export` prints the lines that make the rows of this node and of all below it again.
`import file=<path>` runs such a file; lines that start with `#` are skipped, errors
are listed at the end. **An imported file is a program**: it may have `js` lines.

## In a script

| | |
|---|---|
| `tree.dispatch(line, later)` | run a line, returns the text. `later(text)` gets what a verb with a promise says when it is done; without it that goes to `console.log` |
| `tree.dispatchOk(line)` | `{ ok, text }`, for an exit code; with `pending`, a promise of the same, while a verb is not done |
| `tree.exec(path, verb, opts)` | without the grammar: `{ ok, items, schema }` or `{ ok: false, errors: [{ field, msg }] }`. `opts`: `params`, `where`, `selector`, or `ids`, the ids of rows |
| `tree.replay(text)` | `import` from a text |
| `tree.complete(line, cursor)`, `tree.help(line)`, `tree.prompt()` | for a front-end of your own |
| `tree.subscribe(path, callback)` | called when rows change; returns a function to stop |
| `tree.openModal(url, props)` | from a verb: a fullscreen document over the prompt, see [The REPL](08-repl.md#launching-a-tui-from-the-prompt--the-tui-global) for what it has to be like |
| `cli.quote(word)` | puts the quotes back that a shell took away |

A tool that takes its command from the shell and starts the CLI without one:

```js
var args = argv.slice(1);
if (args.length) {
    var end = function (r) {
        if (r.text) print(r.text);
        if (r.pending) r.pending.then(end);
        else exit(r.ok ? 0 : 1);
    };
    end(tree.dispatchOk(args.map(cli.quote).join(" ")));
} else {
    cli.runTui(tree);
}
```

`cli.runTui(tree, { ttyDevice })` has the prompt on another terminal, as
[`Screen.ttyDevice`](../tui/14-remote.md) has it: a socket, or the
[`Terminal`](../wui/README.md#terminal) of a web page. It is there as long as you keep
what `runTui()` returns. **Whoever can type there can run anything**, since the command
line has the verb `js`: do it only behind a login.

`cli.runView(tree, path, { pollMs })` shows the tree, a table and forms on the full
screen. `pollMs` reads the rows again in that interval, for backends that cannot tell
of a change.

Values are shown with `?` for control characters, so a name from the network cannot
steer the terminal. The text of your own verbs is shown as it is.
