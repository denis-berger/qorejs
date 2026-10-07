# WUI native client — render the Wui vocabulary without a browser

Status: IDEA (2026-10-07). Nothing landed, nothing decided beyond the shape
below. Continues `plans/wui.md` (frame protocol, rungs) and
`plans/wui-local-home.md` §7 ("one source, three hosts" — this adds a fourth
home and a second front-end family).

## 1. Idea

Once WUI is complete, the browser is just one patcher. Build a client that
implements the Wui element vocabulary natively — QML items, not DOM. No HTML,
no CSS mapping, no hydration, no client JS runtime. Same `app.qml`, same frame
protocol, native renderer.

Two modes wanted, and they are **one build, two transports**:

- **Thin client (remote)** — speaks the same ws frames to `--serve-web` /
  `--serve-state`, applies patches to native items instead of DOM. The WUI
  analogue of `--remote-ui` (screen seam already has a native remote renderer;
  the WUI seam currently doesn't).
- **Fat local host** — runs `app.qml` directly under a local `QQmlEngine`
  where `Wui` types ARE the native items; bindings live and direct, no socket
  at all. This is wui-local-home §7 step 3's native host, QML-first.

Motivation on our targets: Chromium on CM3+/CM4S is the heaviest thing in the
system. A native Qt renderer is an order lighter. Bonus: SSH/headless device
access without any browser (Tui host, §5).

## 2. Architecture — one patcher, two transports

```
                ┌─ fat host: engine runs app.qml, Wui = native items (patcher idle)
native Wui      │
elements +     ─┤
native patcher  │   (fat host loopback variant: engine + patcher in-process,
                │    wui-local-home §8 spike 2 with a native patcher)
                └─ thin client: ws frames ← --serve-web / --serve-state
```

The patcher never learns where frames came from. Fat host may bypass the
patcher entirely for the tree (the QML engine does that job); the patcher
exists for frame playback and is exercised by the thin client and by tests.

## 3. One face, two backs

The Wui vocabulary gets two implementations behind one face — same rule as
`Qore.Process` dual JS/QML exposure (house style):

- **Served host** (exists): engine runs `app.qml`, serializes to frames,
  browser patches DOM.
- **Native**: `Element` implementations expose ordinary QML props; the native
  patcher writes those same props from frames. Two consumers of one prop
  surface, zero prop duplication.

Cleanest split: native elements never know whether they are live or framed.
"Live" is just QML bindings doing their job in the fat host; "framed" is the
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
  a per-viewer action (modal frame routes to the acting peer, no `open` prop).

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

## 6. `Element.scripts` and `Element.styles`

- `Element.styles` (CSS) — web-only by nature. Spec marks it web-only; native
  hosts ignore it (theming comes from the host's own skin system, cf. Tui
  skins).
- `Element.scripts` (client logic escape hatch) — needs a documented answer
  per host:
  - thin client: reject at load (spec-level: scripts are web-only for now), or
    later run them against the patcher API in a local engine;
  - fat host: free — the local `QQmlEngine` can host them, though scripts
    written against the web patcher API may still not apply. Same reject-first
    default, revisit when an app asks.

## 7. Transport details

- **Fat host loopback** — no socket; wui-sync feeds the patcher (or nothing,
  if the engine drives the tree directly, §2). Needs the offline
  `import Device` work (wui-local-home §4) to reach device data without a
  seam.
- **Thin client ws** — no browser Origin, but auth is not optional: reuse the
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
2. Tui patcher spike — extend wui-local-home §8 spike 1 (frame logger) into a
   Tui renderer: read frames from a desktop `--serve-web`, apply to Tui
   widgets, send input events back. Proves the whole chain in a day.
3. Fat host spike — `app.qml` under `qoreml` with native Wui types (Tui-backed),
   TodoMVC, no socket.

## 10. Open questions

- Where do the native Wui elements live — new `lib/wui-native` (renderer-agnostic
  patcher) + per-host element sets, or one Tui-flavored module first and split
  later?
- Does the fat host ever need per-viewer semantics (it has one viewer — the
  local one — but modality routing rules should degenerate cleanly)?
- Do hooks (wui.md rung 2) have a native meaning, or are they web-lifecycle-only?
- Scheduling: after wui-local-home §7 step 2 (offline `import Device`),
  alongside step 3 — both modes want it.

## 11. Rules that bind new code (once work starts)

- The frame protocol and the vocabulary spec are the contract; no
  native-client-only extensions without a spec change.
- Never duplicate a prop's semantics between web client and native client —
  the spec is the single description.
- Write-back flush-before-event and per-viewer modality routing hold in every
  host, no exceptions.
