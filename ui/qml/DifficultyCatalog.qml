pragma Singleton
import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

QtObject {
    id: root

    readonly property string label: qsTr("Difficulty")
    readonly property string scopeNote: qsTr("Difficulty changes enemy resources, starting troops and reinforcements only. Enemy tactics never change.")
    readonly property string defaultId: "normal"

    readonly property var entries: [{
            "id": "easy",
            "name": qsTr("Easy"),
            "quip": qsTr("Thin garrisons and slow relief columns leave room to learn the field."),
            "icon": "difficulty_easy",
            "accent": Design.Theme.success
        }, {
            "id": "normal",
            "name": qsTr("Normal"),
            "quip": qsTr("Balanced war chests, full cohorts, and steady reinforcements."),
            "icon": "difficulty_normal",
            "accent": Design.Theme.accent
        }, {
            "id": "hard",
            "name": qsTr("Hard"),
            "quip": qsTr("Deep enemy coffers, reinforced ranks, and relentless relief waves."),
            "icon": "difficulty_hard",
            "accent": Design.Theme.focus
        }, {
            "id": "very_hard",
            "name": qsTr("Brutal"),
            "quip": qsTr("The Senate and Council empty their treasuries to crush your host."),
            "icon": "difficulty_very_hard",
            "accent": Design.Theme.danger
        }]

    function entry(difficultyId) {
        let wanted = String(difficultyId || root.defaultId);
        for (let i = 0; i < root.entries.length; i++) {
            if (root.entries[i].id === wanted)
                return root.entries[i];
        }
        return root.entries[1];
    }

    // How hard a preset is, 0 for the easiest. It is the order of `entries`, which is the
    // order the game ranks its presets in, and -1 for an id that is not one of them.
    function rank_for(difficultyId) {
        for (let i = 0; i < root.entries.length; i++) {
            if (root.entries[i].id === difficultyId)
                return i;
        }
        return -1;
    }

    function name_for(difficultyId) {
        return root.entry(difficultyId).name;
    }

    function icon_for(difficultyId) {
        return root.entry(difficultyId).icon;
    }

    function accent_for(difficultyId) {
        return root.entry(difficultyId).accent;
    }

    function quip_for(difficultyId) {
        return root.entry(difficultyId).quip;
    }

    function signed_percent(multiplier) {
        let delta = Math.round((Number(multiplier) - 1) * 100);
        if (delta === 0)
            return "±0%";
        return (delta > 0 ? "+" : "−") + Math.abs(delta) + "%";
    }

    function summary(preset) {
        if (!preset || preset.resource_multiplier === undefined)
            return "";
        return qsTr("Enemy resources %1 · starting troops %2 · reinforcements %3").arg(root.signed_percent(preset.resource_multiplier)).arg(root.signed_percent(preset.unit_multiplier)).arg(root.signed_percent(preset.wave_multiplier));
    }

    function preset_for(presets, difficultyId) {
        let wanted = String(difficultyId || root.defaultId);
        if (!presets)
            return null;
        for (let i = 0; i < presets.length; i++) {
            if (presets[i].id === wanted)
                return presets[i];
        }
        return null;
    }

    function summary_for(presets, difficultyId) {
        return root.summary(root.preset_for(presets, difficultyId));
    }
}
