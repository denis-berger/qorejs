import QtQml 2.15

QtObject {
    Component.onCompleted: {
        var mod = importModule("./fixtures/esm_mod.mjs");
        if (mod.name !== "esm_mod") {
            console.error("FAIL: name=" + mod.name);
            exit(1);
        }
        if (mod.greet("qml") !== "hello qml") {
            console.error("FAIL: greet");
            exit(1);
        }
        console.log("importModule from qml: OK");
        exit(0);
    }
}
