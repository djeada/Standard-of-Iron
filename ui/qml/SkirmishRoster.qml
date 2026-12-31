import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0
import "skirmish_rules.js" as Rules

ListModel {
    id: players_model

    required property bool economy_only
    required property var selected_map_data
    // Publish the slot list and path together. A change handler on map data
    // alone could still see the previous map's list while bindings reevaluate.
    readonly property var battlefield: ({
            "slots": Rules.player_ids_for_map(selected_map_data),
            "path": selected_map_data ? selected_map_data.path || selected_map_data.file || "" : "",
            "solo": Rules.map_is_solo_playable(selected_map_data)
        })
    readonly property var map_slots: battlefield.slots
    readonly property string selected_map_path: battlefield.path
    readonly property bool solo_playable: battlefield.solo
    property var available_nations: typeof game !== "undefined" && game.setup.nations ? game.setup.nations : []
    property var preferred_commander: null
    readonly property SkirmishNations nations: SkirmishNations {
        available_nations: players_model.available_nations
    }
    property int focused_player_index: 0

    required property SkirmishBases bases

    onBattlefieldChanged: {
        bases.load(battlefield.path);
        initialize_players(selected_map_data, true);
    }

    // The local seat is always first, even when it moves to another slot.
    readonly property var human_seat: count ? get(0) : null
    readonly property var player_configs: get_player_configs()
    readonly property int sides: new Set(player_configs.map(seat => seat.team_id)).size
    readonly property string validation_error: validate_roster()
    onEconomy_onlyChanged: ensure_focus_is_seated()

    function change_nation(index, nation, commander) {
        set(index, {
                "nationId": nation.id,
                "nationName": nation.name
            });
        if (commander)
            set(index, nations.commander_roles(commander));
        apply_nation_color(index);
    }

    function apply_human_preference() {
        if (!preferred_commander || !human_seat)
            return;
        const nation = nations.nation_entry_by_id(preferred_commander.nation);
        if (!nation)
            return;
        change_nation(0, nation, nations.commander_entry_by_troop(nation.id, preferred_commander.troop));
        for (let i = 1; i < count; ++i) {
            const seat = get(i);
            if (seat.team_id === human_seat.team_id || seat.nationId !== nation.id)
                continue;
            const rival = nations.opposing_nation_entry(nation.id, i);
            change_nation(i, rival, nations.least_used_commander_entry(rival.id, players_model, i));
        }
        enforce_city_nations();
    }

    function prefer_human_commander(nationId, troop) {
        preferred_commander = nationId ? {
            "nation": nationId,
            "troop": troop || ""
        } : null;
        apply_human_preference();
    }

    function in_play(seat) {
        return !!(seat && (economy_only ? seat.isHuman : seat.isEnabled));
    }

    function validate_roster() {
        const enabledCount = player_configs.length;
        if (enabledCount < 1)
            return qsTranslate("MapSelect", "Need at least 1 enabled player to start");
        if (!economy_only && enabledCount < 2 && !solo_playable)
            return qsTranslate("MapSelect", "Need at least 2 enabled players to start");
        if (enabledCount >= 2 && sides < 2)
            return qsTranslate("MapSelect", "At least two teams must be selected to start a match");
        const capacity = bases.map_bases.length;
        if (!capacity)
            return "";
        if (enabledCount > capacity)
            return qsTranslate("MapSelect", "This battlefield only has %1 starting bases").arg(capacity);
        if (player_configs.some(seat => !seat.baseKey))
            return qsTranslate("MapSelect", "Every player in play needs a starting base");
        return "";
    }

    function seat_summary(seat) {
        return {
            "colorHex": seat.colorHex,
            "owner": seat.playerName,
            "nationId": seat.nationId,
            "nationName": seat.nationName
        };
    }

    function base_owner_map() {
        const owners = {};
        for (let i = 0; i < count; ++i) {
            const seat = get(i);
            if (seat.baseKey && in_play(seat))
                owners[seat.baseKey] = seat_summary(seat);
        }
        return owners;
    }

    function active_seat(index) {
        if (index < 0 || index >= count)
            return null;
        const seat = get(index);
        return in_play(seat) ? seat : null;
    }

    function focused_seat_base() {
        const seat = active_seat(focused_player_index);
        return seat ? seat.baseKey || "" : "";
    }

    function focused_seat_summary() {
        const seat = active_seat(focused_player_index);
        return seat ? seat_summary(seat) : null;
    }

    function focus_player(index) {
        if (active_seat(index))
            focused_player_index = index;
    }

    function ensure_focus_is_seated() {
        if (active_seat(focused_player_index))
            return;
        for (let i = 0; i < count; ++i) {
            if (in_play(get(i))) {
                focused_player_index = i;
                return;
            }
        }
        focused_player_index = 0;
    }

    function claim_base(key) {
        ensure_focus_is_seated();
        if (active_seat(focused_player_index))
            bases.set_player_base(focused_player_index, key);
    }

    function cpu_name(playerId) {
        return qsTranslate("MapSelect", "CPU %1").arg(Design.Numerals.roman(playerId));
    }

    function team_roles(team) {
        return {
            "team_id": team,
            "teamIcon": Theme.teamIcons[team + 1]
        };
    }

    function color_roles(index, picked) {
        const color = player_color(index);
        return {
            "colorIndex": index,
            "colorHex": color.hex,
            "colorName": color.name,
            "colorPicked": picked
        };
    }

    function append_player(playerId, human, team, nation) {
        const color = Theme.preferredPlayerColor(nation.id, used_player_colors(-1));
        const commander = human ? nations.default_commander_entry(nation.id) : nations.least_used_commander_entry(nation.id, players_model, -1);
        append(Object.assign({
                    "player_id": playerId,
                    "playerName": human ? qsTranslate("MapSelect", "You") : cpu_name(playerId),
                    "nationId": nation.id,
                    "nationName": nation.name,
                    "isHuman": human,
                    "isEnabled": true,
                    "difficulty": default_difficulty(),
                    "baseKey": "",
                    "baseName": ""
                }, color_roles(color, false), team_roles(team), nations.commander_roles(commander)));
    }

    function carry_players() {
        if (count > battlefield.slots.length)
            remove(battlefield.slots.length, count - battlefield.slots.length);
        const oldIds = [];
        for (let i = 0; i < count; ++i)
            oldIds.push(get(i).player_id);
        const ids = Rules.assign_slots(battlefield.slots, oldIds);
        const teamCount = Rules.team_count(count);
        for (let i = 0; i < count; ++i) {
            const team = Math.max(0, Math.min(teamCount - 1, Number(get(i).team_id || 0)));
            set(i, team_roles(team));
            setProperty(i, "player_id", ids[i]);
            if (i > 0)
                setProperty(i, "playerName", cpu_name(ids[i]));
            bases.apply_base(i, "");
        }
        if (typeof game !== "undefined" && Number(game.selected_player_id) !== ids[0])
            game.selected_player_id = ids[0];
    }

    function initialize_players(mapData, carry = false) {
        focused_player_index = 0;
        if (!mapData || !battlefield.slots.length) {
            clear();
            return;
        }
        if (carry && human_seat) {
            carry_players();
        } else {
            clear();
            const requested = typeof game !== "undefined" ? Number(game.selected_player_id) : battlefield.slots[0];
            const playerId = battlefield.slots.includes(requested) ? requested : battlefield.slots[0];
            append_player(playerId, true, 0, nations.nation_entry_at(0));
            apply_human_preference();
        }
        if (count === 1 && battlefield.slots.length > 1)
            append_cpu();
        enforce_city_nations();
        ensure_focus_is_seated();
        bases.reseat_bases();
    }

    function append_cpu() {
        const usedIds = new Set();
        const teamSizes = [0, 0];
        for (let i = 0; i < count; ++i) {
            const seat = get(i);
            usedIds.add(seat.player_id);
            if (seat.team_id === 0 || seat.team_id === 1)
                teamSizes[seat.team_id]++;
        }
        const nextId = battlefield.slots.find(id => !usedIds.has(id));
        if (nextId === undefined)
            return;
        const team = count === 0 || teamSizes[0] < teamSizes[1] ? 0 : 1;
        let nation = nations.nation_entry_at(count);
        for (let i = 0; i < count; ++i) {
            const rival = get(i);
            if (rival.team_id === team)
                continue;
            if (rival.nationId)
                nation = nations.opposing_nation_entry(rival.nationId, count);
            break;
        }
        append_player(nextId, false, team, nation);
    }

    function add_cpu() {
        if (!selected_map_data || count >= battlefield.slots.length)
            return;
        append_cpu();
        enforce_city_nations();
        bases.reseat_bases();
    }

    function remove_player(index) {
        if (index < 0 || index >= count)
            return;
        let p = get(index);
        if (p.isHuman)
            return;
        remove(index);
        ensure_focus_is_seated();
        bases.reseat_bases();
    }

    function used_player_colors(exceptIndex) {
        let usedColors = [];
        for (let i = 0; i < count; i++) {
            if (i !== exceptIndex)
                usedColors.push(get(i).colorIndex);
        }
        return usedColors;
    }

    function player_color(colorIdx) {
        let colors = Theme.playerColors;
        if (colorIdx < colors.length)
            return colors[colorIdx];
        let hex = Theme.playerColorHex(colorIdx);
        return {
            "hex": hex,
            "name": hex.toUpperCase()
        };
    }

    function cycle_player_color(index) {
        if (index < 0 || index >= count)
            return;
        let usedColors = used_player_colors(index);
        const colorCount = Math.max(Theme.playerColors.length, count);
        let newIdx = (get(index).colorIndex + 1) % colorCount;
        while (usedColors.includes(newIdx))
            newIdx = (newIdx + 1) % colorCount;
        set_player_color(index, newIdx);
    }

    function apply_nation_color(index) {
        let seat = get(index);
        let used = used_player_colors(index);
        if (!seat.colorPicked || used.includes(seat.colorIndex))
            set_player_color(index, Theme.preferredPlayerColor(seat.nationId, used), false);
    }

    function set_player_color(index, colorIdx, picked = true) {
        const colorCount = Math.max(Theme.playerColors.length, count);
        if (index < 0 || index >= count || !Number.isInteger(colorIdx) || colorIdx < 0 || colorIdx >= colorCount || used_player_colors(index).includes(colorIdx))
            return;
        set(index, color_roles(colorIdx, picked));
    }

    function default_difficulty() {
        return (typeof game !== "undefined" && game.setup) ? game.setup.preferred_difficulty : DifficultyCatalog.defaultId;
    }

    function cycle_player_difficulty(index) {
        if (index < 0 || index >= count)
            return;
        let seat = get(index);
        if (seat.isHuman)
            return;
        const entries = DifficultyCatalog.entries;
        const current = String(seat.difficulty || DifficultyCatalog.defaultId);
        const at = Math.max(0, entries.findIndex(entry => entry.id === current));
        const next = entries[(at + 1) % entries.length].id;
        setProperty(index, "difficulty", next);
        if (typeof game !== "undefined" && game.setup)
            game.setup.preferred_difficulty = next;
    }

    function cycle_player_team(index) {
        if (index < 0 || index >= count)
            return;
        let p = get(index);
        let teamCount = Rules.team_count(count);
        let newTeamId = (p.team_id + 1) % teamCount;
        set(index, team_roles(newTeamId));
    }

    function city_nation_for(playerId) {
        let cities = Rules.value_for(selected_map_data, "city_nations");
        if (!cities)
            return "";
        let nation = cities[String(playerId)];
        return nation ? String(nation) : "";
    }

    // A city always supplies the nation of its current occupant.
    function enforce_city_nations() {
        for (let i = 0; i < count; ++i) {
            const seat = get(i);
            const wanted = city_nation_for(seat.player_id);
            if (!wanted || seat.nationId === wanted)
                continue;
            const nation = nations.nation_entry_by_id(wanted);
            if (nation)
                change_nation(i, nation, nations.least_used_commander_entry(nation.id, players_model, i));
        }
    }

    function cycle_player_nation(index) {
        if (index < 0 || index >= count || !available_nations || !available_nations.length)
            return;
        const seat = get(index);
        if (city_nation_for(seat.player_id))
            return;
        const current = seat.nationId || available_nations[0].id;
        const at = available_nations.findIndex(nation => nation.id === current);
        const next = nations.nation_entry_at(at + 1);
        change_nation(index, next, nations.least_used_commander_entry(next.id, players_model, index));
    }

    function cycle_player_commander(index) {
        if (index < 0 || index >= count)
            return;
        const seat = get(index);
        const commanders = nations.commanders_for_nation(seat.nationId);
        if (!commanders.length)
            return;
        const current = seat.commanderTroop || commanders[0].troop;
        const at = commanders.findIndex(commander => commander.troop === current);
        set(index, nations.commander_roles(commanders[(at + 1) % commanders.length]));
    }

    function cycle_human_slot() {
        if (battlefield.slots.length < 2 || !human_seat)
            return;
        const slot = battlefield.slots.indexOf(human_seat.player_id);
        choose_human_slot(battlefield.slots[(slot + 1) % battlefield.slots.length]);
    }

    function choose_human_slot(nextId) {
        if (!human_seat || !battlefield.slots.includes(nextId))
            return;
        const humanId = human_seat.player_id;
        if (nextId === humanId)
            return;
        for (let i = 1; i < count; ++i) {
            if (get(i).player_id !== nextId)
                continue;
            const camp = get(i).baseKey;
            set(i, {
                    "player_id": humanId,
                    "playerName": cpu_name(humanId)
                });
            bases.apply_base(i, human_seat.baseKey);
            bases.apply_base(0, camp);
            break;
        }
        setProperty(0, "player_id", nextId);
        if (typeof game !== "undefined")
            game.selected_player_id = nextId;
        enforce_city_nations();
    }

    function toggle_player_enabled(index) {
        if (index < 0 || index >= count)
            return;
        let p = get(index);
        setProperty(index, "isEnabled", !p.isEnabled);
        ensure_focus_is_seated();
    }

    function get_player_configs() {
        let configs = [];
        for (let i = 0; i < count; i++) {
            let p = get(i);
            if (!in_play(p))
                continue;
            configs.push({
                    "player_id": p.player_id,
                    "colorHex": p.colorHex,
                    "colorPicked": p.colorPicked,
                    "team_id": p.team_id + 1,
                    "nationId": p.nationId,
                    "commanderTroop": economy_only ? "" : p.commanderTroop,
                    "isHuman": p.isHuman,
                    "difficulty": p.isHuman ? "" : String(p.difficulty || DifficultyCatalog.defaultId),
                    "baseKey": p.baseKey || ""
                });
        }
        return configs;
    }
}
