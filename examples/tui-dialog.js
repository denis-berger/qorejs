#!/usr/bin/env qorejs
// A plain JS script that pops up a modal TUI dialog, waits for the answer, and
// keeps running — then pops up a second dialog. This is the JS→QML "modal, then
// resume" pattern: qorejs runs one QQmlEngine for both JS and QML, so Qt's own
// loader builtins (Qt.createComponent / createObject) instantiate a .qml
// component straight from JS. No special binding — this is stock Qt/QML.
//
// The dialog (examples/dialog.qml) is a fullscreen Tui Screen with a modal
// Popup. Creating it takes over the terminal; destroying it restores the
// terminal AND frees the one-Screen-per-process slot, so a second dialog works.
//
// Note (V4, quirk #2): no async/await — use .then() chains.

// Show dialog.qml, resolve with the boolean the user chose, and tear the dialog
// down so the terminal is restored before we continue.
function ask(question) {
    // Resolve dialog.qml next to THIS script (Qt.resolvedUrl would anchor on the
    // CWD); __dirname is the qorejs per-script directory global.
    var comp = Qt.createComponent("file://" + __dirname + "/dialog.qml");
    if (comp.status === 3 /* Error */) {
        throw new Error("dialog.qml: " + comp.errorString());
    }
    var dlg = comp.createObject(null, { question: question });  // Screen seizes the terminal
    // signalToPromise resolves with the signal's argument list; done(result) has
    // one arg, so unwrap [0].
    return signalToPromise(dlg, "done").then(function (args) {
        dlg.destroy();   // restores terminal + clears the Screen singleton
        return args[0];
    });
}

ask("Delete the file? This cannot be undone.").then(function (first) {
    print("first answer:", first);
    // Second popup — only possible because destroying the first Screen freed
    // the one-per-process slot.
    return ask("Really quit?");
}).then(function (second) {
    print("second answer:", second);
    exit(0);
}).catch(function (err) {
    print("error:", err);
    exit(1);
});
