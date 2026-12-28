// The page `qorejs --serve-web` puts around a document that is a Tui Screen: one terminal as
// large as the window. serve-web-host.js sets the properties and ends the session with `ended`.
import QtQml
import Wui

Page {
    id: page

    property url document
    property var values: ({})       // what the screen gets besides its terminal
    property QtObject screen: null
    property string problem         // why there is no screen

    signal ended(string why)

    Terminal {
        id: terminal
        css: ({ position: "fixed", inset: "0", height: "auto", outline: "none" })
        attrs: ({ "aria-label": page.title })
    }

    // There is nothing else on the page, so the keyboard is in the terminal, after a reload too.
    onViewersChanged: if (viewers > 0) terminal.focus()

    Component.onCompleted: {
        const component = Qt.createComponent(page.document);
        page.screen = component.createObject(page, Object.assign({ ttyDevice: terminal.device }, page.values));
        if (!page.screen) {
            page.problem = component.errorString() || "the screen could not be made";
            return;
        }
        // As with --serve: a screen that has a signal `done` says itself when it is over, and
        // for any other one Ctrl+C ends it. Later, since the host listens after load().
        const own = page.screen.done;
        if (own && typeof own.connect === "function")
            own.connect(() => Qt.callLater(page.ended, "done"));
        else
            page.screen.interrupted.connect(() => Qt.callLater(page.ended, "Ctrl+C"));
        terminal.focus();
    }
}
