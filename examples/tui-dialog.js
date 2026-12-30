#!/usr/bin/env qorejs
// A script that opens a dialog in the terminal, waits for the answer and opens a second one.
// JS and QML share an engine, so this is Qt's own Qt.createComponent() and createObject().
// dialog.qml takes the terminal when it is made and gives it back when it is destroyed.

// The answer, true or false. The dialog is gone by then.
function ask(question) {
    // Beside this script; Qt.resolvedUrl() would start at the current folder.
    var comp = Qt.createComponent("file://" + __dirname + "/dialog.qml");
    if (comp.status === 3 /* Error */) {
        throw new Error("dialog.qml: " + comp.errorString());
    }
    var dlg = comp.createObject(null, { question: question });  // Screen seizes the terminal
    // signalToPromise gives a list of the arguments: done(result) has one.
    return signalToPromise(dlg, "done").then(function (args) {
        dlg.destroy();   // restores terminal + clears the Screen singleton
        return args[0];
    });
}

ask("Delete the file? This cannot be undone.").then(function (first) {
    print("first answer:", first);
    // Possible because the first Screen is destroyed: there can be one at a time.
    return ask("Really quit?");
}).then(function (second) {
    print("second answer:", second);
    exit(0);
}).catch(function (err) {
    print("error:", err);
    exit(1);
});
