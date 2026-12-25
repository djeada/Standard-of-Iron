pragma Singleton
import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The low wall at the foot of the screen: its measures, its paint, and where the
// pictures of the little men, houses and goods on it are found.
// All measures are in pixels of a screen 1440 high and are multiplied by the unit.
QtObject {
    id: style

    // The top of the wall, on which things stand, and its face, which bears the words.
    readonly property real ledge: 26
    readonly property real face: 78
    readonly property real stone_height: ledge + face
    // Where the feet are, below the far edge of the ledge.
    readonly property real feet: 17
    // How far the tallest figure rises above the wall.
    readonly property real rise: 104
    // The tallest house, the temple, over the top of its stone.
    readonly property real building_rise: 176
    readonly property real map_side: 284

    readonly property color paint: "#a3202a"

    function unit_for(screen_height) {
        return Math.max(screen_height / 1440, 0.68) * Design.A11y.uiScale;
    }

    function builders_of(nation) {
        return ["carthage", "gauls", "iberians"].includes(nation) ? "carthage" : "rome";
    }

    function ink(nation) {
        if (Design.A11y.highContrast)
            return "#1c0a08";
        return style.builders_of(nation) === "carthage" ? "#3d1a4e" : "#5b1614";
    }

    // The ink of what cannot be had now: the same words, washed out.
    function faded_ink(nation) {
        if (Design.A11y.highContrast)
            return "#4a3a30";
        return style.builders_of(nation) === "carthage" ? "#75647c" : "#7d5f4c";
    }

    function stone(nation, pattern) {
        return "qrc:/assets/ui/wall/stone_" + style.builders_of(nation) + "_" + (1 + (pattern + 4) % 4) + ".png";
    }

    function picture(name, nation, bare) {
        const side = name.startsWith("goods/") ? "" : "_" + style.builders_of(nation);
        return "qrc:/assets/visuals/miniatures/" + name + side + (bare ? "_bare" : "") + ".png";
    }
}
