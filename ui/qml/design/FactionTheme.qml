pragma Singleton
import QtQuick 2.15
import StandardOfIron.Core 1.0 as Core

QtObject {
    id: root

    property string activeFaction: ""

    readonly property var neutral: ({
            "id": "",
            "name": qsTr("Standard"),
            "accent": Theme.accent,
            "accentDeep": Theme.borderStrong,
            "glyph": "◈",
            "emblem": "",
            "motto": qsTr("Iron and Ember")
        })

    readonly property var factions: ({
            "roman_republic": ({
                    "id": "roman_republic",
                    "name": qsTr("Roman Republic"),
                    "glyph": "SPQR",
                    "emblem": root.emblemFor("roman_republic"),
                    "motto": qsTr("Senatus Populusque Romanus")
                }),
            "carthage": ({
                    "id": "carthage",
                    "name": qsTr("Carthage"),
                    "glyph": "\u263E",
                    "emblem": root.emblemFor("carthage"),
                    "motto": qsTr("Qart-Ḥadašt")
                }),
            "iron_sepulcher": ({
                    "id": "iron_sepulcher",
                    "name": qsTr("Iron Sepulcher"),
                    "glyph": "\u25C8",
                    "emblem": root.emblemFor("iron_sepulcher"),
                    "motto": qsTr("The watch does not sleep")
                }),
            "gauls": ({
                    "id": "gauls",
                    "name": qsTr("Gallic Allies"),
                    "glyph": "\u25C6",
                    "emblem": root.emblemFor("gauls"),
                    "motto": qsTr("Allies of Carthage from beyond the Po")
                }),
            "iberians": ({
                    "id": "iberians",
                    "name": qsTr("Iberian Allies"),
                    "glyph": "\u25B2",
                    "emblem": root.emblemFor("iberians"),
                    "motto": qsTr("Allies of Carthage from Hispania")
                })
        })

    readonly property var active: root.describe(root.activeFaction)
    readonly property color accent: active.accent
    readonly property color accentDeep: active.accentDeep

    function emblemFor(factionId) {
        var emblems = Core.Theme.nationEmblems;
        return emblems && emblems[factionId] ? emblems[factionId] : "";
    }

    function describe(factionId) {
        if (!factionId)
            return root.neutral;
        var entry = root.factions[factionId];
        if (!entry)
            return root.neutral;
        return Object.assign({}, entry, {
                "accent": Core.Theme.factionAccent(factionId, false),
                "accentDeep": Core.Theme.factionAccent(factionId, true)
            });
    }

    function nameFor(factionId) {
        return root.describe(factionId).name;
    }

    function accentFor(factionId) {
        return root.describe(factionId).accent;
    }

    function glyphFor(factionId) {
        return root.describe(factionId).glyph;
    }
}
