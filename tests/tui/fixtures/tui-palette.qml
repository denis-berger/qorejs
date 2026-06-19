import QtQml 2.15
import Tui 1.0 as Tui

QtObject {
    Component.onCompleted: {
        console.log(Tui.Render.detectPalette());
        exit(0);
    }
}
