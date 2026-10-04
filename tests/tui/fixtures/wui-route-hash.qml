// Hash-mode Router under a page request (wui-dom-check.js `ssr-hash`): the
// fragment never reaches the server, so a render goes by the tab's remembered
// location (wui_loc) and the env handshake corrects a stale one.
import QtQml
import Wui

Page {
    id: page
    title: "route-hash"
    Router { id: router }

    Span { attrs: ({ "data-k": "path" }); text: router.path }
    Main {
        attrs: ({ "data-k": "main" })
        Route { path: "/"; delegate: P { attrs: ({ "data-k": "home" }); text: "home" } }
        Route { path: "/todo/:id"; delegate: P { attrs: ({ "data-k": "todo" }); text: "todo " + params.id } }
    }
}
