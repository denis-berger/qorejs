import QtQml

// Says in the global `ran` what of it has run (tests/test-session.js, rootHas()).
QtObject {
    property string kind: { ran.push("binding"); return "a kind" }
    property QtObject inner: QtObject { Component.onCompleted: ran.push("inner") }
    Component.onCompleted: ran.push("outer")
}
