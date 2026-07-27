import QtQml

// Document loaded into an isolated Session (tests/test-session.js). Exercises
// the three things a host reaches across the seam: an initial property applied
// before componentComplete, a method with a return value, and a multi-arg
// signal relayed to the host engine's callback.
QtObject {
    id: doc

    property int n: 0
    property int seenN: -1          // proves `n` arrived BEFORE completion

    signal bumped(int value, string label)

    function bump(by) {
        n = n + by;
        bumped(n, "doc");
        return n;
    }

    Component.onCompleted: seenN = n
}
