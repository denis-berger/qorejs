import QtQml

// For tests/test-session.js: a property that is set before componentComplete, a method that
// returns something, a signal with two arguments.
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
