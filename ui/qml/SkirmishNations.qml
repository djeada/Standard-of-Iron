import QtQuick 2.15
import "skirmish_rules.js" as Rules

// Look up nation and commander choices without changing any player.
QtObject {
    required property var available_nations

    function nation_entry_at(offset) {
        if (available_nations && available_nations.length)
            return available_nations[offset % available_nations.length];
        return {
            "id": "roman_republic",
            "name": qsTranslate("MapSelect", "Roman Republic")
        };
    }

    function opposing_nation_entry(excludeNationId, offset) {
        if (!available_nations || !available_nations.length)
            return nation_entry_at(0);
        for (let k = 0; k < available_nations.length; k++) {
            const candidate = nation_entry_at(offset + k);
            if (candidate.id !== excludeNationId)
                return candidate;
        }
        return nation_entry_at(offset);
    }

    function nation_entry_by_id(nationId) {
        return available_nations ? available_nations.find(nation => nation.id === nationId) : null;
    }

    function commanders_for_nation(nationId) {
        if (typeof game !== "undefined" && game.setup && game.setup.commanders_for_nation)
            return Rules.variant_list_to_array(game.setup.commanders_for_nation(nationId || ""));
        return [];
    }

    function fallback_commander() {
        return {
            "troop": "",
            "display_name": qsTranslate("MapSelect", "Commander"),
            "battlefield_role": ""
        };
    }

    function default_commander_entry(nationId) {
        return commanders_for_nation(nationId)[0] || fallback_commander();
    }

    function commander_entry_by_troop(nationId, troop) {
        const commanders = commanders_for_nation(nationId);
        return commanders.find(commander => commander.troop === troop) || commanders[0] || null;
    }

    function least_used_commander_entry(nationId, roster, skipIndex) {
        const commanders = commanders_for_nation(nationId);
        if (!commanders.length)
            return fallback_commander();
        const uses = new Map();
        for (let i = 0; i < roster.count; ++i) {
            if (i === skipIndex)
                continue;
            const troop = roster.get(i).commanderTroop;
            uses.set(troop, (uses.get(troop) || 0) + 1);
        }
        return commanders.reduce((best, candidate) =>
                (uses.get(candidate.troop) || 0) < (uses.get(best.troop) || 0) ? candidate : best);
    }

    function commander_field(entry, key) {
        if (!entry)
            return "";
        return String(entry[key] || "");
    }

    function commander_roles(commander) {
        return {
            "commanderTroop": commander_field(commander, "troop"),
            "commanderName": commander_field(commander, "display_name"),
            "commanderRole": commander_field(commander, "battlefield_role"),
            "commanderBonus": commander_field(commander, "bonus_summary"),
            "commanderAura": commander_field(commander, "passive_aura"),
            "commanderRally": commander_field(commander, "rally_ability")
        };
    }
}
