// §9.18a per-viewer navigation (plans/020-wui.md): a --broadcast document whose
// Router { perViewer: true } gives every viewer its own location. The sync
// registry holds the UNION of the routes (a route lives while any viewer — or
// the document — is on it); each peer's frame stream is a PROJECTION of that
// union to the routes its location matches. Driven by wui-dom-check.js
// `peerroute` against `--serve-web --broadcast`.
import QtQml
import Wui

Page {
    id: page
    title: "peerroute"
    broadcast: true

    Router { id: router; mode: Router.Path; perViewer: true }

    // One counter per route: a tick inside a route reaches only the viewers
    // that are on it (and runs only while one is — the delegate's Timer).
    property int homeTicks: 0
    property int otherTicks: 0
    property int itemTicks: 0
    // A keyed Repeater inside a route: a reorder is an `mv`, whose index is
    // per peer under the projection.
    property var rows: [{ id: 1 }, { id: 2 }, { id: 3 }]

    Header {
        // Shared chrome — every viewer's stream has it, whatever its route.
        Small { attrs: ({ "data-k": "chrome" }); text: "peerroute" }
        // A document navigation: the server's navigate() moves EVERYONE.
        Button {
            attrs: ({ "data-k": "allToItem" })
            text: "everyone to /item/9"
            onClicked: router.navigate("/item/9")
        }
    }

    Main {
        Route {
            path: "/"
            delegate: Section {
                Div { attrs: ({ "data-k": "home" }); text: "home ticks=" + page.homeTicks }
                Timer { interval: 120; running: true; repeat: true; onTriggered: page.homeTicks++ }
            }
        }
        Route {
            path: "/other"
            delegate: Section {
                Div { attrs: ({ "data-k": "other" }); text: "other ticks=" + page.otherTicks }
                Div {
                    Repeater {
                        model: page.rows
                        keyField: "id"
                        delegate: Span {
                            attrs: ({ "data-k": "row-" + modelData.id })
                            text: "row" + modelData.id
                        }
                    }
                }
                Button {
                    attrs: ({ "data-k": "shuffle" })
                    text: "shuffle"
                    onClicked: page.rows = [{ id: 2 }, { id: 3 }, { id: 1 }]
                }
                Timer { interval: 120; running: true; repeat: true; onTriggered: page.otherTicks++ }
            }
        }
        Route {
            path: "/item/:id"
            delegate: Section {
                Div { attrs: ({ "data-k": "item" }); text: "item " + params.id + " ticks=" + page.itemTicks }
                Timer { interval: 120; running: true; repeat: true; onTriggered: page.itemTicks++ }
            }
        }
        // The §9.18a escape: a Route nested inside another route's delegate is
        // DOCUMENT-routed — its nodes belong to the outer route's projection,
        // and it evaluates against the document's path.
        Route {
            path: "/nest"
            delegate: Section {
                Div { attrs: ({ "data-k": "nest" }); text: "nest outer" }
                Route {
                    path: "/nest/deep"
                    delegate: Div { attrs: ({ "data-k": "deep" }); text: "deep" }
                }
            }
        }
    }
}
