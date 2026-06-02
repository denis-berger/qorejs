import QtQml 2.15
import Tui 1.0

// Verify Stack shows only the currentIndex child.

Screen {
    id: root

    Vbox {
        padding: 1

        Stack {
            id: stack
            Tui.fillWidth: true

            Label { text: "PAGE_ALPHA" }
            Label { text: "PAGE_BETA" }
            Label { text: "PAGE_GAMMA" }
        }
    }

    Timer {
        interval: 50
        repeat: true
        running: true
        property int step: 0
        onTriggered: {
            step++;

            if (step === 1) {
                // Initial state: currentIndex=0, PAGE_ALPHA visible
                if (stack.count !== 3) {
                    console.error("FAIL count=" + stack.count);
                    exit(1);
                }
                if (stack.currentIndex !== 0) {
                    console.error("FAIL currentIndex=" + stack.currentIndex);
                    exit(1);
                }
                var snap = root.inspect();
                if (snap.indexOf("PAGE_ALPHA") < 0) {
                    console.error("FAIL: PAGE_ALPHA missing: " + snap);
                    exit(1);
                }
                if (snap.indexOf("PAGE_BETA") >= 0) {
                    console.error("FAIL: PAGE_BETA visible at index 0");
                    exit(1);
                }
                if (snap.indexOf("PAGE_GAMMA") >= 0) {
                    console.error("FAIL: PAGE_GAMMA visible at index 0");
                    exit(1);
                }
                stack.currentIndex = 1;

            } else if (step === 2) {
                // After render: PAGE_BETA visible
                var snap2 = root.inspect();
                if (snap2.indexOf("PAGE_BETA") < 0) {
                    console.error("FAIL: PAGE_BETA missing at index 1");
                    exit(1);
                }
                if (snap2.indexOf("PAGE_ALPHA") >= 0) {
                    console.error("FAIL: PAGE_ALPHA still visible at index 1");
                    exit(1);
                }
                stack.currentIndex = 2;

            } else if (step === 3) {
                // After render: PAGE_GAMMA visible
                var snap3 = root.inspect();
                if (snap3.indexOf("PAGE_GAMMA") < 0) {
                    console.error("FAIL: PAGE_GAMMA missing at index 2");
                    exit(1);
                }
                if (snap3.indexOf("PAGE_ALPHA") >= 0) {
                    console.error("FAIL: PAGE_ALPHA still visible at index 2");
                    exit(1);
                }
                if (snap3.indexOf("PAGE_BETA") >= 0) {
                    console.error("FAIL: PAGE_BETA still visible at index 2");
                    exit(1);
                }
                console.error("STACK_OK");
                exit(0);
            }
        }
    }

    Timer { interval: 5000; running: true; onTriggered: { console.error("FAIL timeout"); exit(1) } }
}
