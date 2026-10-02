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
`plans/wui.md`.

> **Status — rung 1, slice 2.** Elements, the tree-sync, events, input-owned
> values, the inbound whitelist, login, the keyed `Repeater`, `focus()`.
> TodoMVC runs (`examples/wui/todo.qml`). **Not yet:** `Router`, `Viewport`,
> surviving a reconnect (a reload is a fresh instance), broadcast mode,
> client-side hooks.

## Running

```bash
qorejs --serve-web <app.qml> [host:port] [--web-root <dir>]
```

| Path | Serves |
|---|---|
| `/` | the shell page: an empty `<div id="wui">`, the outage veil, the login form |
| `/_qore/wui.js` | the DOM patcher |
| `ws /wui` | one session per connection |
| `/_qore/login`, `/_qore/logout`, `/_qore/session` | [browser login](../tui/15-device-state.md#browser-login), same as `--serve-state` |
| anything else | the `--web-root` directory, if you gave one (stylesheets, images) |

**One browser connection gets one instance of the document** (one `Session`, an
isolated engine). Two tabs do not share state; put shared state in `Sql`/`Fs`.
`QOREJS_MAX_SESSIONS` caps live engines. Every engine runs on one thread, so a
handler that blocks (a long synchronous `Sql` query) stalls every browser. Move
that work to a `Worker`.

Keep `--web-root` to assets only. The document's source is never served unless
you put it there.

## Elements

The root is always `Page { title; stylesheets; principal }`. Its children are
HTML elements, one QML type per tag, named after the tag:

`Div`, `Span`, `P`, `H1`, `H2`, `H3`, `H4`, `Strong`, `Em`, `Small`, `Code`, `Pre`, `Hr`, `Section`, `Article`, `Header`, `Footer`, `Main`, `Nav`, `Aside`, `Ul`, `Ol`, `Li`, `Table`, `Thead`, `Tbody`, `Tr`, `Th`, `Td`, `A`, `Img`, `Label`, `Button`, `Form`, `Input`, `Textarea`, `Select`, `Option`.

…and `Element { tag: "dialog" }` for anything not on the list, and `Repeater`
for lists (below). Non-element
children (`Timer`, `Connections`, `NetworkAccessManager`, …) nest anywhere, as in
Tui.

**Every element** has:

| Property | |
|---|---|
| `text` | a leading text node: rendered **before** the element's children, and only that node changes when it updates |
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

A delegate may declare `required property var modelData` / `required property
int index` instead of reading the context names. Delegates belong to the
`Repeater`: `destroy()` on one is refused, so change the model instead.

## Focus

`focus()` on any element moves the browser's keyboard focus there. It works from
`Component.onCompleted` too, since the call waits until the element reaches the
browser. TodoMVC uses it for the new-todo field and for the edit field a
double-click opens:

```qml
Label { text: modelData.title; onDoubleClicked: { row.editing = true; edit.focus() } }
```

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
  one exception: before relaying an event, the browser sends that same
  element's pending value first. So inside a handler on the input itself,
  `value` is current. That is how `onBlurred: commit(edit.value)` works,
  since `blurred` carries no payload.

Never reformat a value while it is being typed (an `onValueChanged` that writes
back something different). Every such write moves the caret.

## Styling

Use CSS. Put your stylesheets in `--web-root` and list them in
`Page { stylesheets: ["app.css"] }`. Bind `classes` to state for anything
dynamic. `css` is there for one-off values. `:hover`, `:focus` and transitions
belong in the stylesheet, never in a binding: a binding would cross the network
on every mouse move.

## Security

Every frame a browser sends is treated as hostile. The device accepts only what
the rendered page could legitimately send:

1. the node exists in this connection's tree;
2. the event is one the document handles on that node;
3. the node and its ancestors are visible, and it is not `disabled`;
4. a write targets an input-owned property (`value`, `checked`) and nothing else;
5. arguments have the declared count and types, and strings are capped at 64 KiB;
6. at most 100 frames/s (bursts of 200). After 20 refused frames the device
   closes the connection.

So `disabled: !page.confirmed` is enforced on the device, not just drawn. You
write no security code for this.

**Who may connect** works as on `--serve-state`. With `QOREJS_REMOTE_TOKEN`,
`_TOKENS` or `_ACL` set, the browser logs in once and holds an HttpOnly session
cookie, and `Page.principal` names who it is. A foreign `Origin` is always
refused. Use `QOREJS_TLS_CERT`/`_KEY` (https) whenever a login is involved. See
[Browser login](../tui/15-device-state.md#browser-login).

## Testing

`tests/tui/test-wui-rung1.sh` runs the real `wui.js` inside qorejs against a fake
DOM (`tests/tui/wui-dom-check.js`), plus a hostile raw client. It also drives
TodoMVC through its own class names, including the edit-in-place test: a
half-typed edit has to survive another row being toggled and removed. With
`QOREJS_WEB_SMOKE=1` it renders the fixture and TodoMVC in headless Chrome.

## Adding an element

Elements are generated. Add the element to `lib/wui/wui-schema.json`: its tag,
typed properties (with how each is applied in the browser), and events (with
what each carries). Then run `qorejs lib/wui/codegen.js`. The same table drives
the device-side whitelist and the browser patcher, so nothing else changes.
