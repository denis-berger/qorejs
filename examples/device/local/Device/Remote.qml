// The LOCAL stand-in for the relay singleton. Running against real hardware in
// the same process, there is no link to lose — so `connected` is simply always
// true and the two failure signals never fire.
//
// Keeping the singleton (rather than dropping it) is what lets an app document
// bind `Remote.connected` unconditionally: the same file runs local or remote,
// and only the module behind `import Device` changes. "The import is the seam."
pragma Singleton
import QtQml

QtObject {
    readonly property bool connected: true
    signal disconnected()
    signal interfaceChanged()

    // The remote relay dials its endpoint again; locally there is nothing to
    // reconnect to, so this is a no-op that keeps the API identical.
    function reconnect() {}
}
