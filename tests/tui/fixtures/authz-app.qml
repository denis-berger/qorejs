// Minimal app for the authz projection test: import the codegen'd Device module
// (forcing its generation), then exit. The harness inspects the generated proxy
// source (QOREJS_PROXY_DUMP) — this document only needs to load and terminate.
import QtQml
import Device

QtObject {
    // Reference the proxy type so the import is live (the import alone resolves,
    // but be explicit). objectName "AuthzDevice" ⇒ this is the generated type.
    property AuthzDevice dev: AuthzDevice {}

    property Timer exitTimer: Timer { interval: 50; onTriggered: Qt.exit(0) }
    Component.onCompleted: exitTimer.start()
}
