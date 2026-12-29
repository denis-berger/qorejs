// A document over the prompt of an InlineRegion: tui.open() of the REPL
// (app/qorejs/repl-tui.qml) and core.openModal() of a CLI (lib/cli-tui.qml). What the document
// has to be like: docs/qorejs/08-repl.md. It is an ordinary item and no second Screen: there is
// one terminal. While it is up, two members of it count that are optional:
//   property bool interceptCtrlC      — for the region, set back at the end
//   function hostKeyPressed(key,text) — gets every key that no item has taken
//
// spec = {
//   region:     the InlineRegion
//   input:      the Input of the prompt
//   promptRow:  the row with the prompt, hidden meanwhile
//   onClosed:   optional, called at the end
// }
// spec.modalState is ours, null while nothing is up. A front-end whose request comes from
// inside its own dispatch has to wait until that is over.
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

// Returns whether it is up. Else fail(msg) was called, and the prompt is there again.
function open(spec, url, props, settle, fail)
{
    if (isUp(spec)) {
        fail("a modal is already open");
        return false;
    }

    var comp = Qt.createComponent(url);
    // Ready is 1; a local file is loaded at once. The enum is not there in a .pragma library.
    if (comp.status !== 1) {
        fail(String(comp.errorString()).replace(/\n$/, ""));
        return false;
    }

    // First the terminal, so that the document's Component.onCompleted sees the size. The Input
    // must lose its focus: setting it again when it is still true would do nothing.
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

// Every end comes through here. `error`: reject.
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

// For the region's onKeyPressed, while a document is up.
function forwardKey(spec, key, text)
{
    var st = spec.modalState;
    if (st === null || st === undefined)
        return;
    if (typeof st.view.hostKeyPressed === "function")
        st.view.hostKeyPressed(key, text);
}
