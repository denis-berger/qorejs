import QtQml
import Tui as Tui

QtObject {
    Component.onCompleted: {
        console.log(Tui.Render.detectPalette());
        exit(0);
    }
}
