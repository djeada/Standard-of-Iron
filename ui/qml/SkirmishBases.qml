import QtQuick 2.15
import "skirmish_rules.js" as Rules

// The roster owns all claims. A disabled opponent keeps its camp until a
// deliberate swap, even while the preview shows only the settlement.
QtObject {
    id: root

    required property var roster
    property var map_bases: []

    function load(path) {
        if (path && typeof game !== "undefined" && game.setup && game.setup.map_bases)
            map_bases = Rules.variant_list_to_array(game.setup.map_bases(path));
        else
            map_bases = [];
    }

    function base_entry(key) {
        const wanted = String(key || "");
        if (!wanted)
            return null;
        return map_bases.find(base => String(base.key) === wanted) || null;
    }

    function base_name_for(key) {
        let entry = base_entry(key);
        return entry ? String(entry.name) : "";
    }

    function roster_index_for_base(key, exceptIndex) {
        let wanted = String(key || "");
        if (wanted === "")
            return -1;
        for (let i = 0; i < roster.count; i++) {
            if (i === exceptIndex)
                continue;
            if (String(roster.get(i).baseKey || "") === wanted)
                return i;
        }
        return -1;
    }

    function free_base_for(playerId, index) {
        const free = map_bases.filter(base => roster_index_for_base(base.key, index) === -1);
        // Generated armies have supplies at their own camps. Keep the
        // unclaimed barracks available for capture unless a player moves.
        if (roster.selected_map_data && roster.selected_map_data.preferHomeBases) {
            const home = free.find(base => Number(base.defaultPlayerId) === Number(playerId));
            if (home)
                return String(home.key);
        }
        const team = roster.get(index).team_id;
        const enemies = [];
        const allies = [];
        for (let i = 0; i < roster.count; ++i) {
            const seat = roster.get(i);
            if (i === index || !roster.in_play(seat))
                continue;
            const claimed = base_entry(seat.baseKey);
            if (claimed)
                (seat.team_id === team ? allies : enemies).push(claimed);
        }
        return Rules.choose_base(free, playerId, enemies, allies);
    }

    function apply_base(index, key) {
        roster.setProperty(index, "baseKey", String(key || ""));
        roster.setProperty(index, "baseName", base_name_for(key));
    }

    function set_player_base(index, key) {
        if (index < 0 || index >= roster.count)
            return;
        let wanted = String(key || "");
        if (base_entry(wanted) === null)
            return;
        let previous = String(roster.get(index).baseKey || "");
        if (wanted === previous)
            return;
        let holder = roster_index_for_base(wanted, index);
        apply_base(index, wanted);
        if (holder >= 0)
            apply_base(holder, previous);
    }

    function cycle_player_base(index) {
        if (index < 0 || index >= roster.count || map_bases.length === 0)
            return;
        let current = String(roster.get(index).baseKey || "");
        const start = Math.max(0, map_bases.findIndex(base => String(base.key) === current));
        for (let step = 1; step <= map_bases.length; step++) {
            let candidate = map_bases[(start + step) % map_bases.length];
            if (roster.economy_only || roster_index_for_base(candidate.key, index) === -1) {
                set_player_base(index, String(candidate.key));
                return;
            }
        }
    }

    function reseat_bases() {
        let claimed = [];
        for (let i = 0; i < roster.count; i++) {
            let key = String(roster.get(i).baseKey || "");
            if (key !== "" && base_entry(key) !== null && claimed.indexOf(key) === -1) {
                claimed.push(key);
                roster.setProperty(i, "baseName", base_name_for(key));
                continue;
            }
            apply_base(i, "");
        }
        for (let j = 0; j < roster.count; j++) {
            if (String(roster.get(j).baseKey || "") !== "")
                continue;
            apply_base(j, free_base_for(roster.get(j).player_id, j));
        }
    }
}
