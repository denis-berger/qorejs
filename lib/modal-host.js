// Fullscreen-modal hosting for an InlineRegion front-end — the shared body of
// app/qorejs/repl-tui.qml's `tui.open()` and lib/cli-tui.qml's core.openModal
// handler (plans/done/019-tui-from-repl.md's mechanism, in one place instead of two
// near-verbatim copies that had already drifted).
//
// A modal is an ordinary Tui item (NOT a second Screen/InlineRegion — the
// one-controlling-terminal guard would refuse that) which declares
// `signal done(var result)`, funnels every close path through one emitter, and
// never calls Qt.quit() (that would end the front-end's session, not the
// modal). Two optional members the host honours while it is up:
//   property bool interceptCtrlC     — applied to the region, restored on close
//   function hostKeyPressed(key,text) — every key, after item dispatch
//
// The front-end builds a `spec` and calls open()/close(); the modal's lifetime
// state lives in spec.modalState (one object per phase — null while no modal
// is up, {view, savedIntercept, settle, fail} while one is). The spec is the
// front-end's own wiring, so a host that parks requests on a Timer (the CLI,
// whose verbs run synchronously inside dispatch) keeps that deferral on its
// side; the REPL's TuiHost already emits modalRequested over a queued
// connection and needs none.
//
// spec = {
//   region:     the InlineRegion (needs fullscreen, createItem, grantInitialFocus,
//               interceptCtrlC)
//   input:      the prompt Input (focus is dropped on open, restored on close)
//   promptRow:  the row holding the prompt (hidden on open)
//   onClosed:   optional, called after every close (e.g. re-derive the prompt)
// }
.pragma library

function isUp(spec)
{
    return spec.modalState !== null && spec.modalState !== undefined;
}

function restorePrompt(spec)
{
    spec.region.fullscreen = false;   // replays anything log()'d while fullscreen
    spec.promptRow.visible = true;
    spec.input.focus = true;
}

// open(spec, url, props, settle, fail) — put `url` up as a fullscreen modal.
// Returns true when it went up; every failure goes through fail(msg), and the
// prompt is restored first so the front-end stays usable.
function open(spec, url, props, settle, fail)
{
    if (isUp(spec)) {
        fail("a modal is already open");
        return false;
    }

    var comp = Qt.createComponent(url);
    // QQmlComponent.Status: Null=0 Ready=1 Loading=2 Error=3. A local-file URL
    // loads synchronously, so anything but Ready is a hard failure (the
    // `Component` enum global isn't visible from a .pragma library — compare
    // the int, like lib/cli.js's runTui).
    if (comp.status !== 1) {
        fail(String(comp.errorString()).replace(/\n$/, ""));
        return false;
    }

    // Take the whole terminal BEFORE creating the modal, so its
    // Component.onCompleted already sees the fullscreen size. Focus must be
    // dropped explicitly: Input.focus is already true, and setting an
    // already-true focus is a no-op, so re-showing would not re-request it.
    spec.input.focus = false;
    spec.promptRow.visible = false;
    spec.region.fullscreen = true;

    // `done` may come from the modal's Component.onCompleted, when it is not up yet:
    // `early` keeps the result until it is.
    var st = { view: null, settle: settle, fail: fail,
               savedIntercept: spec.region.interceptCtrlC };
    var hasDone = false, early = null;
    var view = spec.region.createItem(comp, props || {}, function (item) {
        hasDone = item.done !== undefined;
        if (hasDone) item.done.connect(function (result) {
            if (spec.modalState === st) close(spec, result, null);
            else if (early === null) early = { result: result };
        });
    }, function () {
        st.view = null;
        if (spec.modalState === st) close(spec, undefined, "the modal was destroyed");
    });
    if (!view) {
        restorePrompt(spec);
        fail(String(comp.errorString()).replace(/\n$/, "") || "failed to instantiate " + url);
        return false;
    }
    if (!hasDone) {
        view.destroy();
        restorePrompt(spec);
        fail(url + " must declare `signal done(var result)`");
        return false;
    }

    st.view = view;
    if (view.interceptCtrlC !== undefined)
        spec.region.interceptCtrlC = view.interceptCtrlC;
    spec.modalState = st;
    spec.region.grantInitialFocus();
    if (early !== null) close(spec, early.result, null);
    return true;
}

// Single teardown funnel. `error` non-null rejects instead of resolving.
function close(spec, result, error)
{
    var st = spec.modalState;
    if (st === null || st === undefined)
        return;
    spec.modalState = null;
    if (st.view) st.view.destroy();     // null: destroyed by somebody else
    spec.region.interceptCtrlC = st.savedIntercept;
    restorePrompt(spec);
    if (error !== null && error !== undefined) {
        if (st.fail) st.fail(error);
    } else if (st.settle) {
        st.settle(result);
    }
    if (typeof spec.onClosed === "function")
        spec.onClosed();
}

// A key arrived while a modal is up: the modal owns the keys. Called by the
// region's onKeyPressed AFTER item dispatch — a modal wanting a host-level key
// (e.g. Ctrl-D) declares hostKeyPressed and gets it forwarded.
function forwardKey(spec, key, text)
{
    var st = spec.modalState;
    if (st === null || st === undefined)
        return;
    if (typeof st.view.hostKeyPressed === "function")
        st.view.hostKeyPressed(key, text);
}
