// Router + Route + Viewport fixture (wui-dom-check.js `route`/`path`). The
// mode comes from the document — wui-route-path.qml sets Router.Path.
import QtQml
import Wui

Page {
    id: page
    title: "route"
    property alias router: router
    Router { id: router }
    Viewport { id: vp }

    Span { attrs: ({ "data-k": "path" }); text: router.path + (router.query.q ? "?q=" + router.query.q : "") }
    Span { attrs: ({ "data-k": "bp" }); text: vp.breakpoint }
    Span { attrs: ({ "data-k": "nomatch" }); text: router.path + (router.match("/nowhere") === null ? " null" : " NOT-NULL") }
    Nav {
        A { attrs: ({ "data-k": "to-b" }); href: router.mode === Router.Path ? "/b" : "#/b"; text: "b" }
        A { attrs: ({ "data-k": "to-todo" }); href: "/todo/5"; text: "todo 5" }
        Button { attrs: ({ "data-k": "go" }); onClicked: router.navigate("/todo/7") }
        Button { attrs: ({ "data-k": "back" }); onClicked: router.back() }
    }
    Main {
        attrs: ({ "data-k": "main" })
        Route { path: "/"; delegate: P { attrs: ({ "data-k": "home" }); text: "home" } }
        Route { path: "/b"; delegate: P { attrs: ({ "data-k": "b" }); text: "page b" } }
        Route { path: "/todo/:id"; delegate: P { attrs: ({ "data-k": "todo" }); text: "todo " + params.id } }
    }
    Div { attrs: ({ "data-k": "wide-only" }); visible: vp.breakpoint === "wide"; text: "sidebar" }
}
