# WUI (`plans/020-wui.md`, docs `docs/wui/`)

Host: `app/qorejs/serve-web-host.js`; browser client: `lib/web/`.

## Rules

- Every host refuses a foreign `Origin`. A page request gets document content
  only by a trusted Host (`shared.trustedHost` — DNS rebinding) and only for a
  navigation, within the SSR budget (4 unclaimed per peer, half the engine cap
  in all — 020-wui.md §11.11).
- Who the client is: `shared.clientAddress()` / `socketAddress()`, never `remoteAddress` or
  `peerAddress()` as they are; whether pages come over https: `shared.servedSecurely()`, never the
  listener's scheme. Behind a web server both are its own (`plans/033-wui-web-app.md`).
- Which user it is: `sessions.whoIs(peer, headers)` only, with the real peer and not
  `clientAddress()`. Behind it is a cookie (`webSessions`) or the web server's login
  (`proxyLogins`, `QOREJS_PROXY_USER_HEADER`), where no name means refused.
- `Repeater.model` is a `QJSValue` (identity). A property with a type takes none: give a delegate
  its `modelData` through `keyed::valueFor()` (`lib/keyed-list/`, shared with Tui).
- Browser client (`lib/web/wui.js`): the user's own input lives in `node.own`, the
  server's in `node.values`; never compare the DOM with either to find an edit (a
  browser normalises values). The inline-HTML scanner exists twice
  (`wui-html.cpp` `TagReader`, `wui.js` `tagReader`): change both.
  Tests without a server: `tests/test-wui-client.js` on `tests/tui/fake-dom.js`.
- Flush all pending write-backs before any event.
- Server HTML is first paint only — hydration re-applies every prop from the
  embedded frames.
- Modality is a per-viewer action — no `open` prop; the modal frame routes to
  the acting peer.
- Under `Router { perViewer: true }` the registry is the document's, each peer's
  stream a projection: a node's rm reaches whoever HAD it, an mv's index is per
  peer, nav is never rebroadcast, a nested Route is document-routed.
- A context property is set with `WuiSlot::setName()`, never
  `QQmlContext::setContextProperty()` (V4 quirk #42: the collector frees the name).
- `connectNotify`/`disconnectNotify` can run under Qt's connection lock: post an
  event there, never emit or call `sender()`.
- A write the control could not have made (`readOnly`, disabled `Fieldset`, no such
  `Option`) is dropped and answered with the device's value, not counted; only what
  no honest browser sends is a violation. Tests: `tests/test-wui-sync.qml`.
- `Terminal` (`wui-terminal.*`, `web/terminal.js`) and Tui know nothing of each other: between them
  is a `QIODevice` with the frames of `StreamTty`. What it shows is not to be trusted: text nodes
  only, never an answer to a request in it (that would arrive as typed text). Tests:
  `tests/test-wui-terminal.js`, in Chrome `tests/tui/test-wui-terminal.sh`.
- Thread-per-connection parked (§9.6a): only a synchronous handler stalls —
  cure it with a `Worker`.
- CLI web view (`lib/cli-web`) calls `core.exec` only, never `dispatch`; write
  controls under `readOnly` are never CREATED (absent, not hidden).

## Native client (`plans/028-wui-native-client.md`, IDEA) — rules once work starts

The vocabulary spec is the single description of a prop — no web/native
duplication; the client library is one codebase, browser and native backends
change together; the V4 language floor binds only documents wanting native
parity (serve-web check advisory, `QOREJS_WUI_FLOOR=off`); write-back
flush-before-event and per-viewer modality routing hold in every host.
