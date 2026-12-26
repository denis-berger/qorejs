import QtQml
import Tui

Screen {
    Component.onCompleted: {
        // Print the marker AFTER the alt-screen has been entered; once we
        // exit, the marker stays in the captured PTY output below.
        console.log("SCREEN_OK");
        exit(0);
    }
}
