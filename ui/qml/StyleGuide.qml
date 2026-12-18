pragma Singleton
import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

QtObject {
    id: root

    readonly property var backdrops: ["qrc:/assets/visuals/load_screen_1.png", "qrc:/assets/visuals/load_screen_2.png", "qrc:/assets/visuals/load_screen_3.png"]

    function icon_path(filename) {
        return Design.Icons.artPath(filename);
    }
}
