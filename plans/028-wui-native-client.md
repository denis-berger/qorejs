# WUI native client — render the Wui vocabulary without a browser

Status: IDEA (2026-10-07). Nothing landed, nothing decided beyond the shape
below. Continues `plans/020-wui.md` (frame protocol, rungs) and
`plans/027-wui-local-home.md` §7 ("one source, three hosts" — this adds a fourth
home and a second front-end family).

## 1. Idea

Once WUI is complete, the browser is just one patcher. Build a client that
implements the Wui element vocabulary natively — QML items, not DOM. No HTML,
no CSS mapping, no hydration, no client JS runtime. Same `app.qml`, same frame
protocol, native renderer.

Two modes wanted, and they are **one build, two transports** ("remote" and
"local", not thin/fat — the remote client is a full Qt-enabled client):

- **Remote client** — speaks the same ws frames to `--serve-web` /
  `--serve-state`, applies patches to native items instead of DOM. The WUI
  analogue of `--remote-ui` (screen seam already has a native remote renderer;
  the WUI seam currently doesn't). Still a full Qt-enabled client — not thin.
- **Local host** — runs `app.qml` directly under a local `QQmlEngine`
  where `Wui` types ARE the native items; bindings live and direct, no socket
  at all. This is wui-local-home §7 step 3's native host, QML-first.

Motivation on our targets: Chromium on CM3+/CM4S is the heaviest thing in the
system. A native Qt renderer is an order lighter. Bonus: SSH/headless device
access without any browser (Tui host, §5).

## 2. Architecture — one patcher, two transports

```
                ┌─ local host: engine runs app.qml, Wui = native items (patcher idle)
native Wui      │
elements +     ─┤   (local host loopback variant: engine + patcher in-process,
native patcher  │    wui-local-home §8 spike 2 with a native patcher)
                └─ remote client: ws frames ← --serve-web / --serve-state
```

The patcher never learns where frames came from. The local host may bypass
the patcher entirely for the tree (the QML engine does that job); the patcher
exists for frame playback and is exercised by the remote client and by tests.

## 3. One face, two backs

The Wui vocabulary gets two implementations behind one face — same rule as
`Qore.Process` dual JS/QML exposure (house style):

- **Served host** (exists): engine runs `app.qml`, serializes to frames,
  browser patches DOM.
- **Native**: `Element` implementations expose ordinary QML props; the native
  patcher writes those same props from frames. Two consumers of one prop
  surface, zero prop duplication.

Cleanest split: native elements never know whether they are live or framed.
"Live" is just QML bindings doing their job in the local host; "framed" is the
patcher setting the same props. No `am I remote` flag inside elements.

## 4. Prerequisite — the vocabulary spec

Non-negotiable first step, useful even if no native client ever lands: a
written spec of the Wui vocabulary as a contract independent of the web
client's implementation:

- element list (rung 0–2 set),
- prop semantics per element (types, defaults, write-back props),
- event names and payloads,
- patch/frame semantics (add/rm/mv, per-viewer projection under
  `--broadcast`),
- the hard rules: flush all pending write-backs before any event; modality is
  a per-viewer action (modal frame routes to the acting peer, no `open` prop);
- the **client profile** for `Element.styles` and `Element.scripts` (§6) —
  what a client must support for write-once, what is web-only.

Clients implement the spec, not the web client's behavior. The spec is also
what makes parity testable (§7).

## 5. Renderer choice

qorejs links no QtQuick (fixed, CLAUDE.md). The native renderer lives in its
own host app/target; the patcher + element implementations are renderer-facing
but the host binary is new. Options, all valid against the same patcher:

- **Tui host first** (recommended): reuses the whole existing stack (`lib/tui`),
  SSH story for devices, smallest parity surface (no full visual fidelity
  demanded), and the element vocabulary maps well (`Input`, `Button`, `List`,
  `Table`, `Progress`…).
- **QtQuick host**: full visual parity with the web client; new dependency
  tree, new host app.
- **Widgets host**: possible, least interesting.

## 6. `Element.styles` and `Element.scripts` — write once

Goal: styles and scripts behave the same in every client. Achievable at a
bounded price — the spec defines a **client profile** for each, and we own
both ends of the JS runtime (browser and qorejs's own V4).

- **Styles: a CSS profile, not CSS.** The spec restricts `Element.styles` to
  flat declarations over the vocabulary's own prop surface (box model, colors,
  typography, flex) plus a short state-selector list — nothing else. Native
  clients implement a profile parser, not a CSS engine (Qt Widgets QSS is
  already close; a Tui host maps declarations to theme roles). In-profile
  styles are write-once; out-of-profile CSS is web-only and spec-marked.
- **Scripts: one portable client library.** The browser client (patcher,
  hooks, script glue) is already JS. Factor it into portable JS over a
  pluggable **element backend** — browser backend talks DOM, native backend
  talks QML items through a small interface (`create`/`set`/`rm`/`mv`/
  `event`). The SAME client-library code then runs in the browser and under
  V4 (`require()`-loadable, no browser globals), so `Element.scripts` execute
  identically in every client.
- **Profile hazards** (rules, not hopes):
  - client scripts may use only the WUI client API — no `fetch`/
    `localStorage`/`window`; polyfill the rare legit need or reject at load;
  - V4 is the language floor for `Element.scripts` (no `async`/`await`,
    quirk #2; no object spread, quirk #37 — arrows, template literals, `?.`,
    `??`, array spread fine). The browser being MORE capable is the trap:
    out-of-floor syntax works there and silently diverges on native. So
    enforce, don't just document: the serve-web host IS V4 — it
    syntax-checks (parses, doesn't run) `Element.scripts` at load and
    warns/refuses out-of-profile syntax. Semantic escapes (`fetch`) surface
    in the parity test (§8). Floor lifts with Qt bumps — re-probe, widen the
    profile.

The portable client library is the real write-once lever: it also becomes the
single artifact the parity test (§8) exercises on both backends.

## 7. Transport details

- **Local host loopback** — no socket; wui-sync feeds the patcher (or nothing,
  if the engine drives the tree directly, §2). Needs the offline
  `import Device` work (wui-local-home §4) to reach device data without a
  seam.
- **Local host event path** — with the patcher bypassed (§2), events and
  write-backs must NOT go through frame serialization: native Wui elements
  connect the same semantics directly (write-back props write straight back,
  event handlers connect straight on). The spec's event semantics are the
  contract; the local host implements them with direct connections, not by
  looping frames through itself. Modality: one viewer — the local one — the
  modal frame routes to it trivially.
- **Remote client as viewer** — the client IS a viewer, one `Session`-equivalent,
  entitled to the same resume/grace story a browser tab gets
  (`QOREJS_WEB_GRACE`), the same per-viewer projection under `--broadcast`,
  and Router navigation routing. Not "a browser minus the browser" — a peer.
- **Remote client ws** — no browser Origin, but auth is not optional: reuse the
  admission-token path. No https-forcing-wss constraint (that's a browser
  rule); plain ws or TLS per threat model.

## 8. Parity and cost

Second renderer = permanent parity burden. Mitigations:

- vocabulary is small (rung 0–2);
- same `app.qml` runs against web client and native client — that diff IS the
  parity test;
- spec (§4) defines "correct", so parity is checkable, not vibes.

## 9. Spikes (cheapest first)

1. Vocabulary spec skeleton — enumerate current elements/props/events/patches
   from `lib/wui` + web client; mark web-only bits.
   **Status: skeleton LANDED 2026-10-07 — `docs/wui/spec.md`.** Generated half
   points at `wui-schema.json` (no duplication); hand-written half covers base
   prop semantics, keyed reconcile, the full wire frame table (both
   directions), hard rules (flush-before-event, epoch conflict, per-viewer
   modality), language floor, web-only surface. Open rows in the spec itself:
   CSS-profile property list, non-DOM input extractor mapping, hook API
   enumeration, `hook` frame detail.
   Exit: is the inventory complete enough to write the CSS-profile property
   list? where does the web client's behavior differ from any written-down
   rule (those become spec bugs)? what does the event vocabulary lack for
   non-DOM input (Tui `KeyEvent`, mouse cells vs DOM events)?
2. Portable client library spike — extract the web client's patcher over an
   element-backend interface, `require()` it under qorejs, apply frames to a
   stub backend. Proves §6 write-once for scripts.
   Exit: what DOM assumptions LEAK through the current patcher (list them —
   they size the backend interface); is the backend interface from §6 the right
   shape or does it need split/merge. (Language floor already verified clean:
   `lib/web/wui.js` has zero `async`/`await`, no spread.)
3. Tui backend spike — extend wui-local-home §8 spike 1 (frame logger) into a
   Tui renderer: read frames from a desktop `--serve-web`, apply to Tui
   widgets, send input events back. Proves the whole chain in a day. Done as a
   backend for the spike-2 library — not a standalone patcher (avoids throwaway).
   Exit: frame apply + event round-trip actually work; which elements map
   cleanly to Tui and which don't (Box/flex vs Tui layout — first real
   profile-pressure test); does reconnect/resume matter for a native viewer.
4. Local host spike — `app.qml` under `qoreml` with native Wui types (Tui-backed),
   TodoMVC, no socket.
   Exit: do native Wui types hold the SAME prop surface the patcher would
   write (§3's no-duplication claim, verified not asserted); does modality
   degenerate cleanly with one viewer (answers §11's open question); direct
   event/write-back path vs patcher-mediated — which felt right in practice.

Spike 2 before 3 (3 consumes 2's interface). Spike 4 last — it consumes
answers from all three.

## 10. When to start (decided 2026-10-07)

Split by artifact — WUI is not finished, and that gates differently per piece:

- **Spec skeleton (spike 1): anytime, independent of WUI maturity.** Capture,
  not commitment — and it matures WUI itself: writing prop semantics down
  surfaces web-client-vs-rules divergences (WUI bugs found for free).
  Inventory is GENERATED from `wui-schema.json` + `elements/`, so the spec
  stays fresh by regeneration, not maintenance.
- **Portable client library (spike 2): opportunistic.** Standalone value
  (parity harness, V4 testability) but refactors a live web client — churn
  while WUI moves. Trigger: first concrete need, not curiosity.
- **Tui backend + local host (spikes 3, 4): WAIT.** Second client on a moving
  vocabulary multiplies churn (every element change = two implementations +
  spec update). Same guard as wui-local-home §7 step 3: only when an app
  demands it. Start when BOTH hold: (a) an app actually asks — SSH/headless
  device UI, browser-less phone story, or measured CM4 Chromium pain — and
  (b) vocabulary delta rate near zero (WUI's open rows 9.11/9.12 closed,
  local-home sequence settled).

## 11. Open questions

- Where do the native Wui elements live — new `lib/wui-native` (renderer-agnostic
  patcher) + per-host element sets, or one Tui-flavored module first and split
  later?
- Does the local host ever need per-viewer semantics (it has one viewer — the
  local one — but modality routing rules should degenerate cleanly)?
- Do hooks (020-wui.md rung 2) have a native meaning, or are they web-lifecycle-only?
- Scheduling: after wui-local-home §7 step 2 (offline `import Device`),
  alongside step 3 — both modes want it.

## 12. Rules that bind new code (once work starts)

- The frame protocol and the vocabulary spec are the contract; no
  native-client-only extensions without a spec change.
- Never duplicate a prop's semantics between web client and native client —
  the spec is the single description.
- Write-back flush-before-event and per-viewer modality routing hold in every
  host, no exceptions.
- The client library is ONE codebase — browser and native backends behind the
  element-backend interface; a change lands in both or neither.
- Client scripts and styles stay inside the spec'd client profile (§6);
  out-of-profile use is web-only and must be spec-marked in the same change
  that introduces it.
