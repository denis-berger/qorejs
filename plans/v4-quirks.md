# V4 quirks — audit & re-verification pass

Status: design note / standing TODO. No version assignment.

## Why this exists

`CLAUDE.md` carries a list of ~30 "V4 quirks worth knowing before adding
bindings" — hard-won gotchas about how Qt's V4 JS engine (under `QQmlEngine`)
behaves. They've saved real time. **But some of them are stale, over-broad, or
were only ever observed in one narrow case and generalized into a blanket
rule.** A wrong-but-cautious quirk is not free: it makes us rename methods,
mirror enums, add forwarders, and avoid patterns that may actually work — i.e.
we pay a permanent design tax to route around a bug that might be narrower than
written, or already fixed in our Qt.

Concrete precedent (2026-06, commit `8732708`): quirk **#11** claimed
"V4 always calls the shorter one" for same-name overloads, motivating the
`QDateTime` `toString(fmt)` → `format(fmt)` rename. A controlled probe on
**Qt 6.8.2** (the exact build the quirks were "observed on") showed overloads
dispatch correctly by arity (`0/1/2/3`, incl `0-vs-1`, `1-vs-2`) and by param
type for same-arity — the failure did **not** reproduce. The quirk was rewritten
to state empirical behavior + the narrower likely trigger. One down, ~29 to go.

## The task

Do a deliberate pass over **every** numbered quirk in `CLAUDE.md`. For each:

1. **Reproduce the failure** with a minimal probe (temporary `Q_INVOKABLE`s on a
   throwaway/`Sys`-style class, or a tiny `.js`/`.qml`), then revert the probe.
   Same method used in `8732708` — cheap: edit `lib/qore-qml`, rebuild that one
   target, run `qorejs -e '...'`.
2. **Find the true scope.** Does it fire always, or only for a specific type /
   arity / inheritance shape / registration path (`newQMetaObject` vs
   `newQObject` vs declarative `QML_ELEMENT`)? Pin the boundary.
3. **Check if it still applies** on our Qt (currently 6.8.2) — some may be
   fixed-since-observed patch bugs.
4. **Rewrite the note** to match reality: state what was *measured*, the narrow
   trigger, and the actionable rule ("prefer X; only do the workaround if a test
   shows the failure"). Don't delete history — explain what the workaround was
   for and when it's still needed.
5. **Leave a regression test** where practical, so a Qt bump re-checks it.

## Likely suspects to scrutinize first

Quirks most at risk of being over-broad or version-dependent (verify, don't
assume — this list is a starting hypothesis, not a verdict):

- **#1** inherited `Q_ENUM`s don't propagate through `newQMetaObject()` — exact
  conditions? (mirroring enums everywhere is a real cost)
- **#3** JS signal handlers receive only the FIRST arg of a multi-arg signal —
  still true? all signal paths?
- **#11** same-name overloads — DONE (rewritten 2026-06), use as the template.
- **#12** can't pass wrapper objects as typed C++ `const Foo&` params — which
  conversions exactly fail?
- **#16 / #20** raw `QObject*` only surfaces slots + `Q_PROPERTY`, not public
  methods; inherited slots not always surfaced — registration-path specific?
- **#2** `async`/`await` rejected — recheck on each Qt bump (this one gates a lot
  of ergonomics; worth knowing the moment it changes).

## Method notes / cautions

- **Pin the Qt version in every finding.** A quirk's truth value is
  version-scoped; `6.8.2` today, but Buildroot targets may differ. Note the
  version next to each verified claim (as #11 now does).
- **Test all three registration seams** — a quirk true for imperative
  `newQMetaObject`/`newQObject` may not hold for declarative `QML_ELEMENT`
  (the `lib/qore-qml` / `Tui` path), and vice versa.
- **Revert probes before committing** (grep the touched header for the probe
  name → expect 0). Keep the experiment out of the shipped binary.
- This is incremental: knock off a quirk or two whenever touching nearby
  bindings. No big-bang required.

## Done

- #11 same-name overload resolution — verified on 6.8.2, note rewritten,
  regression covered by `tests/test-qore-singletons.js` (`which`, `randomInt`
  exercise 1-vs-2-arg dispatch). Commit `8732708`.
