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

    // The letters of a name, measured large and once. Measured at the size in which they
    // are painted, they would still have the old size while a wall is laid anew.
    readonly property int letter_height: 27
    readonly property FontMetrics letters: FontMetrics {
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.painted(4 * style.letter_height, 1)
        font.bold: true
    }

    function length_of(words) {
        return style.letters.advanceWidth(words) / 4;
    }

    function unit_for(screen_height) {
        return Math.max(screen_height / 1440, 0.68) * Design.A11y.uiScale;
    }

    function builders_of(nation) {
        return ["carthage", "gauls", "iberians"].includes(nation) ? "carthage" : "rome";
    }

    // Whose stones they are. The dead have some of their own, but no little men.
    function quarry_of(nation) {
        return nation === "iron_sepulcher" ? "grave" : style.builders_of(nation);
    }

    function ink(nation) {
        if (Design.A11y.highContrast)
            return "#1c0a08";
        return {
            "rome": "#5b1614",
            "carthage": "#3d1a4e",
            "grave": "#23251e"
        }[style.quarry_of(nation)];
    }

    // The ink of what cannot be had now: the same words, washed out.
    function faded_ink(nation) {
        if (Design.A11y.highContrast)
            return "#4a3a30";
        return {
            "rome": "#7d5f4c",
            "carthage": "#75647c",
            "grave": "#5f6152"
        }[style.quarry_of(nation)];
    }

    // How a guard stands that has taken this much of the strain it can bear.
    function guard_words(strain, broken) {
        return broken ? qsTr("broken") : strain > 0.75 ? qsTr("almost broken") : strain > 0.25 ? qsTr("cracked") : qsTr("sound");
    }

    function stone(nation, pattern) {
        return "qrc:/assets/ui/wall/stone_" + style.quarry_of(nation) + "_" + (1 + (pattern + 4) % 4) + ".png";
    }

    // The battlements that stand for a life, and what is left of a fallen one.
    function block(nation) {
        return "qrc:/assets/ui/wall/block_" + style.quarry_of(nation) + ".png";
    }

    function rubble(nation) {
        return "qrc:/assets/ui/wall/rubble_" + style.quarry_of(nation) + ".png";
    }

    // What only one people has. Whoever takes it from them still has theirs.
    readonly property var only_built_by: ({
            "troops/elephant": "carthage",
            "buildings/elephant_stables": "carthage",
            "buildings/mercenary_camp": "carthage",
            "buildings/castra": "rome",
            "buildings/fabrica": "rome"
        })

    // Which figure stands for a kind of troops. A commander is always himself.
    function figure(kind) {
        if (!kind)
            return "";
        return (["commander", "consul", "organizer"].some(rank => kind.includes(rank)) ? "commanders/" : "troops/") + kind;
    }

    function picture(name, nation, bare) {
        const side = name.startsWith("goods/") ? "" : "_" + (style.only_built_by[name] || style.builders_of(nation));
        return "qrc:/assets/visuals/miniatures/" + name + side + (bare ? "_bare" : "") + ".png";
    }
}
