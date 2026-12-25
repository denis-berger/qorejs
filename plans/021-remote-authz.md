# Per-peer authorization on the remote seams

> **Status: STATE seam IMPLEMENTED (2026-07-29); SCREEN seam (§6) IMPLEMENTED
> (2026-08-05).** §1–§5 met a compiler and are covered by
> `tests/tui/test-rung5-authz{,-log}.sh`; §6 is covered by
> `tests/tui/test-serve-authz{,-doc,-log}.sh`. What landed matches the decisions
> below with two refinements: a required-role value may be a string **or an
> array** of roles (`"temp":["ro","admin"]` — cheap generalization that avoids
> the worst flat-role surprise), and the env form defaults a named principal's
> log grant to empty (none) since it cannot express one. Still open: §7
> (revocation/expiry, audit trail, rate limiting). Companion to
> `plans/009-tui-remote.md`, whose §10.13 landed the *admission* gate this builds on.
>
> **Review round (2026-07-30)** hardened four things the first cut got wrong:
> the principal table is null-prototype and resolved through one own-property
> lookup (a token naming an `Object.prototype` member authenticated); the two
> layers are now composable in practice — the legacy `QOREJS_REMOTE_TOKEN` is
> admitted as the `@` full-surface principal beside a table, and a peer carries
> the shared admission secret in the header with its own identity in
> `QOREJS_REMOTE_PRINCIPAL_TOKEN`, since one shared secret cannot name anybody;
> a grant glob's `.` is a literal (`dev.net` no longer covers `devXnet`); and the
> per-role projection cache is disabled when a document defines `_authorize`,
> which is otherwise frozen at first connect while the other three enforcement
> points stay live. Enums are projected, and unidentified peers are capped
> (`QOREJS_MAX_PENDING`).

## 1. The gap

`HttpServer.setWebSocketAuth(fn)` (shipped 2026-07-28, `remote-shared.js:77`)
answers exactly one question: **may this peer open a connection**. It is a
bearer-token compare plus an `Origin` allow-list, and its verdict is a boolean.

Everything past the upgrade is uniform. On the STATE seam
(`--serve-state device.qml`) every admitted peer receives the same `iface`
frame, the same full `dump`, the same NOTIFY/signal broadcast, and may `call`
anything on the same method allow-list. That allow-list is not a permission
model — it is the `_`-prefix convention (`serve-state-host.js:150`), a single
device-wide "internal vs published" line that every peer sees identically.

So a device that publishes both `readTemperature()` and `reboot()` cannot
admit a monitoring peer without also handing it the reboot button. The credential
proves membership, not entitlement.

Three properties the design must keep, because they are already load-bearing:

- **Zero config ⇒ today's behavior.** No ACL configured means every admitted
  peer keeps the full published surface. This is a device on a private link;
  it must not regress into refusing everything.
- **The `_` convention is the floor, not a layer.** `_name` stays internal to
  *everyone*. An ACL may narrow the published surface; it may never re-open a
  `_` member.
- **Multi-client fan-out semantics survive** (§10.5): one device object,
  process-lifetime NOTIFY connections, per-peer provenance suppression.
  Authorization is a per-peer *filter over* that fan-out, not a return to
  per-peer connections.

## 2. Identity — an in-band `hello`, not a correlated upgrade verdict

**Decision: the peer authenticates itself in-band, with the first frame.**

```
client -> {"t":"hello","token":"<credential>","proto":1}
host   -> {"t":"welcome","principal":"ops","caps":["src"]}   // then iface, dump, ...
     or -> {"t":"error","code":"unauthorized"} + close
```

The host resolves `token → principal` from its own table (§3), attaches the
principal to the peer record, and only then sends `iface`. A socket that has not
said `hello` within a timeout (~5 s) is dropped; it receives nothing before it
does.

### Why not correlate the upgrade verdict to the socket

The obvious alternative is to let the auth hook return `{principal: "ops"}` and
have C++ carry it to the `QWebSocket`. It cannot, today: `QHttpServer` runs the
upgrade verifier against a `QHttpServerRequest` and delivers the socket later,
through a separate `newWebSocketConnection` signal, with no user-data channel
between them. Making it work needs

- `remoteAddress`/`remotePort` added to `buildRequestObject`
  (`js-http-server.cpp:588`, neither is exposed today),
- `peerPort()` added to the `JsWebSocket` wrapper (only `peerAddress()` exists,
  `js-http-server.cpp:336`),
- a pending-verdict map keyed on `(addr, port)`, consumed on match, with a TTL —
  because a denied or abandoned upgrade leaves an entry behind and TCP reuses
  ports.

That is real C++ for a correlation the application layer can simply not need.

The objection to `hello` is that a peer could present a *different* token than
the one that got it through the upgrade. That is not an escalation: the host
validates whatever it is given against the same table, so the peer is
authenticated by the credential it presents. The upgrade gate remains coarse
admission (rate-limits unknown peers, keeps browsers honest via `Origin`); the
`hello` is the identity. The two are independent on purpose — a deployment may
run admission with no token at all and still have per-peer roles.

Honest costs, recorded so nobody rediscovers them:

- An admitted-but-unauthenticated socket exists for the timeout window. It has
  a peer record (so it can be dropped) but no log backend, no dump, no
  subscription.
- The token traverses the application channel as well as the handshake header.
  Both are inside the same TLS session, so this leaks nothing new — but it does
  mean a host that logs raw frames logs credentials. The `▶`/`◀` frame echoes
  are already muted per-category (`serve-state-host.js:51`); `hello` must be
  redacted regardless of that mute.
- Option A (correlated verdict) stays available later as a pure optimization:
  it changes where the principal comes from, not what the policy says about it.

## 3. Policy — deployment supplies the role, the document supplies the rule

**Decision: two halves, split by what changes independently, plus an escape
hatch.**

**Half 1 — `principal → role`, a deployment concern.** Lives beside
`QOREJS_REMOTE_TOKEN`, in the environment for the trivial case and a JSON file
for a real one:

```
QOREJS_REMOTE_TOKENS='admin:s3cr3t,ops:0psT0ken,ro:public'
QOREJS_REMOTE_ACL=/etc/qorejs/device-acl.json     # supersedes the env form
```

The existing single `QOREJS_REMOTE_TOKEN` keeps working and means one
unnamed principal with the full published surface — i.e. today.

**Half 2 — `member → required role`, an interface concern.** It belongs in the
device document, beside the members it names, because it versions with them: a
renamed method must not silently lose its rule. QML has no annotation syntax, so
it rides the convention that is already there — a document-internal `_acl`
property, invisible to peers by the `_` rule:

```qml
// device.qml
property var _acl: ({
    "*":       "ro",                        // default for unnamed members
    "reboot":  "admin",
    "ledOn":   { read: "ro", write: "ops" },
    "temp":    "ro",
    "alarm":   { signal: "ops" }
})
```

**Escape hatch — `_authorize(principal, action, name) -> bool`.** An optional
document function, consulted when a rule needs runtime state ("reboot only when
idle", "this peer owns this actuator right now"). It is checked *after* the
declarative rule passes, never instead of it: it can only narrow. A member no
rule names passes the rule, so the hook is asked about that too (since
2026-12-25; before, it was skipped there and a hook without an `_acl` did nothing).

### Action vocabulary

Four verbs, because signals are not reads:

| verb | covers |
|------|--------|
| `r` | property appears in `iface`, in `dump`, and in NOTIFY broadcast |
| `w` | inbound `set` accepted |
| `x` | inbound `call` accepted |
| `s` | signal relayed to this peer |

`s` is separate from `r` deliberately: a signal is host-initiated broadcast, so
folding it into `r` would mean a peer that may read one property starts
receiving every event the device emits. A member named in `_acl` with a bare
role string gets the verbs its *kind* implies (property ⇒ `rw`, method ⇒ `x`,
signal ⇒ `s`); the object form (`{read:, write:, signal:}`) narrows.

Roles are flat and compared by name. No hierarchy in v1 — `admin` is not
implicitly `ops`. If a deployment wants that, it lists both. Hierarchy is easy
to add later and impossible to remove.

## 4. Enforcement — four points, and it is not a control unless all four hold

1. **`iface` projection.** Built per peer, after `hello`. The client's codegen
   then emits only what the peer may touch, so its UI is correct by
   construction rather than by discipline.
2. **`dump` + NOTIFY/signal fan-out.** `broadcast()` gains a per-peer filter
   alongside the existing provenance suppression. Both are per-peer; neither
   replaces the other.
3. **Inbound `set` / `call`.** Re-checked host-side on every frame, always. The
   projection is a convenience for honest clients; the gate is here. A raw
   hostile peer is the only thing that can exercise this path, which is exactly
   why `tests/tui/rung5-acl.js` speaks the wire by hand — the same shape covers
   this.
4. **Log subscription.** The per-peer `CallbackBackend` already exists; its
   `LogFilter` must be intersected with the principal's category grant. Without
   this, a peer denied `reboot` still reads the device's own narration of
   somebody else's reboot — the control would be a UI decoration.

Two shipped features collide with the projection and need explicit answers:

- **The version-guard hash (§10.14) becomes per-principal.** It must be computed
  over the *projected* descriptor, not the full one. A client compares against
  its own stored hash, so this stays correct; but a principal whose role changes
  gets `interfaceChanged()` and a clean restart, which is the right outcome.
- **Source serving (`{t:"srcget"}`, §10.3) hands over the whole document**, which
  reveals every member including denied ones and the `_acl` itself. It becomes
  its own capability (`src`), granted per role, default off for anything but the
  full-surface principal. `QOREJS_SERVE_SOURCE` stays the master switch.

## 5. Deny semantics — hidden reads, refused writes

- **Read-denied ⇒ hidden.** The member never appears in the peer's `iface`; an
  inbound frame naming it gets the existing `no property X` error. No existence
  disclosure.
- **Write/exec-denied on a member the peer can read ⇒ explicit
  `{t:"error",code:"forbidden",name:...}`.** Existence is already disclosed by
  the projection, so hiding the reason only makes the client undebuggable.

Every deny is logged host-side with principal + member + verb. This is the only
place the design *adds* log volume, and it is the part an operator actually
needs.

## 6. The SCREEN seam — the document is the policy

> **LANDED (2026-08-05).** All three knobs below ship. The credential rides the
> application channel as a `hello` TEXT frame (mirroring the state seam's §2
> handshake), resolved through the same shared `lookupPrincipal`; the host
> withholds the session until hello (pending cap `QOREJS_MAX_PENDING`, 5 s
> timeout), then `Session.load`s it with `principal` as an initial property.
> `tcp://` is refused under authz — it bypasses `HttpServer`/`installAuth`
> entirely, so it can carry neither a hello nor an upgrade gate. Covered by
> `tests/tui/test-serve-authz{,-doc,-log}.sh`.

`--serve` has no metaobject to gate: the peer sends keystrokes and receives
ANSI. Per-member ACLs are meaningless there. Two host-level knobs, and then it
is the document's problem:

- **Principal reaches the session as an initial property** —
  `Session.load(url, {principal: "ops", ttyDevice: sock})`, beside the existing
  `ttyDevice`. `createWithInitialProperties` already applies props before
  `componentComplete`, so a served document can branch on it during creation.
- **Principal selects the document.** A `principal → app.qml` map in the host
  config (`QOREJS_SERVE_DOCS` env, or a `doc` field on a `QOREJS_REMOTE_ACL`
  JSON entry — JSON supersedes env, matching the token-table precedence), so
  "ops gets the dashboard, admin gets the shell" needs no in-document branching
  at all; an unmapped principal falls back to the argv document.
- **The log subscription is a grant, not a default.** `QOREJS_SERVE_LOG` is the
  transport opt-in; per-session attribution landed (`Log.trackOrigins` +
  `LogBackend::setOriginFilter`), and under authz the principal's category grant
  (`log` field) clamps the subscription through the same seam-agnostic
  `attachLogBackend`/`applyLogFilter` the state seam uses.

## 7. Open, deliberately

- **Revocation / expiry.** A token is currently valid for the socket's lifetime.
  Cheapest answer: reloading the ACL closes every peer, and they reconnect. A
  TTL with a re-`hello` is more surgical and more machinery; no evidence yet
  that a device needs it.
- **Audit trail.** Does `LogRecord` grow a `principal` beside `origin`, or is
  authz logging just ordinary records with the principal in the message? The
  former is a wire/ABI change to the `Log` plugin for one consumer; the latter
  is unstructured. Undecided.
- **Rate limiting.** An authorized peer can still call an expensive method in a
  loop. Out of scope here; it is a resource control, not an authorization one.
  The one exception already built is `QOREJS_MAX_PENDING`: with no upgrade gate
  in front, unidentified sockets are the un-gated window, so their number is
  bounded (default 8). Bounding is not limiting — a peer may still reconnect.
- **Per-peer authorization on rung 4** (the scene seam) has no analog yet, and
  waits for the seam itself.
