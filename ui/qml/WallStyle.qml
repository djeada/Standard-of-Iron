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
    // The room of a figure that stands alone, be it a man, an elephant or a temple.
    readonly property size alone: Qt.size(150, rise - 8)
    readonly property real map_side: 284
    // The stones that are laid in rows: an order, and something that can be made.
    readonly property size order_tile: Qt.size(112, 88)
    readonly property size offer_tile: Qt.size(128, 128)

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

    // The tablet of a great foe: the "tablet" itself, all of its "paint", or its "flakes".
    function tablet(layer, quarry) {
        return "qrc:/assets/ui/wall/" + layer + "_" + quarry + ".png";
    }

    // What there is one picture of: only one people has it, and whoever takes it from them
    // still has theirs, or it looks the same in everybody's hands.
    readonly property var pictured_once: ({
            "commanders/carthage_bow_commander": "carthage",
            "commanders/carthage_spear_commander": "carthage",
            "commanders/carthage_sword_commander": "carthage",
            "commanders/roman_field_commander": "rome",
            "commanders/roman_legion_organizer": "rome",
            "commanders/roman_veteran_consul": "rome",
            "troops/grave_priest": "rome",
            "troops/skeleton_archer": "rome",
            "troops/skeleton_swordsman": "rome",
            "troops/elephant": "carthage",
            "buildings/elephant_stables": "carthage",
            "buildings/mercenary_camp": "carthage",
            "buildings/castra": "rome",
            "buildings/fabrica": "rome",
            "buildings/barricade": "rome",
            "buildings/spikes": "rome",
            "buildings/snare_trap": "rome",
            "buildings/burning_oil": "rome",
            "buildings/incendiary_barrel": "rome"
        })

    // Which figure stands for a kind of troops. A commander is always himself.
    function figure(kind) {
        if (!kind)
            return "";
        return (["commander", "consul", "organizer"].some(rank => kind.includes(rank)) ? "commanders/" : "troops/") + kind;
    }

    function picture(name, nation, bare) {
        // Empty jugs have a single pose. Changing the fill and pose in the
        // same frame can briefly request the unpainted version.
        if (name === "gear/jug_empty")
            bare = false;
        const side = name.startsWith("goods/") ? "" : "_" + (style.pictured_once[name] || style.builders_of(nation));
        return "qrc:/assets/visuals/miniatures/" + name + side + (bare ? "_bare" : "") + ".png";
    }
}
