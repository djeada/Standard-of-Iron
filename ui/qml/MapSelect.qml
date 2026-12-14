import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Item {
    id: root

    property var maps_model: (typeof game !== "undefined" && game.setup.maps) ? game.setup.maps : []
    property bool maps_loading: (typeof game !== "undefined" && game.setup.maps_loading) ? game.setup.maps_loading : false
    property int selected_map_index: -1
    property var selected_map_data: null
    property string selected_map_path: ""
    property var map_slots: []
    property var map_bases: []
    property int focused_player_index: 0
    property string validation_error: ""
    property var available_nations: []
    readonly property var nation_colors: ({
            "roman_republic": [0, 5],
            "carthage": [1, 7],
            "iron_sepulcher": [6, 2]
        })
    property int roster_revision: 0
    property string human_nation_name: ""
    property string human_commander_name: ""
    property string human_commander_role: ""
    property string human_commander_bonus: ""
    property string human_commander_aura: ""
    property string human_commander_rally: ""

    readonly property bool has_selection: selected_map_data !== null
    property alias roster: players_model
    property var difficulty_presets: (typeof game !== "undefined" && game.setup) ? game.setup.difficulty_presets : []

    signal map_chosen(string map_path, var player_configs)

    readonly property int starting_gold: (typeof game !== 'undefined' && game.setup) ? game.setup.starting_gold : 500
    signal observe_requested(string map_path)
    signal cancelled
    readonly property alias record_replay: recording_options.record_match
    readonly property alias record_replay_view: recording_options.record_view

    MapThumbnails {
        id: map_thumbnails
    }

    onMaps_modelChanged: Qt.callLater(function () {
            if (selected_map_data !== null || !maps_model || (maps_model.length || 0) <= 0)
                return;
            list.currentIndex = 0;
            select_map(0);
        })

    function refresh_available_nations() {
        if (typeof game !== "undefined" && game.setup.nations)
            available_nations = game.setup.nations;
        else
            available_nations = [];
    }

    function default_nation_entry() {
        if (available_nations && available_nations.length > 0)
            return available_nations[0];
        return {
            "id": "roman_republic",
            "name": qsTr("Roman Republic")
        };
    }

    function commanders_for_nation(nationId) {
        if (typeof game !== "undefined" && game.setup && game.setup.commanders_for_nation)
            return variant_list_to_array(game.setup.commanders_for_nation(nationId || ""));
        return [];
    }

    function default_commander_entry(nationId) {
        let commanders = commanders_for_nation(nationId);
        if (commanders.length > 0)
            return commanders[0];
        return {
            "troop": "",
            "display_name": qsTr("Commander"),
            "battlefield_role": ""
        };
    }

    function least_used_commander_entry(nationId, skipIndex) {
        let commanders = commanders_for_nation(nationId);
        if (commanders.length === 0)
            return default_commander_entry(nationId);
        let best = commanders[0];
        let bestUses = -1;
        for (let c = 0; c < commanders.length; c++) {
            let uses = 0;
            for (let i = 0; i < players_model.count; i++) {
                if (i !== skipIndex && players_model.get(i).commanderTroop === commanders[c].troop)
                    uses++;
            }
            if (bestUses < 0 || uses < bestUses) {
                best = commanders[c];
                bestUses = uses;
            }
        }
        return best;
    }

    function commander_field(entry, key) {
        if (!entry)
            return "";
        return String(entry[key] || "");
    }

    function nation_entry_at(offset) {
        if (!available_nations || available_nations.length === 0)
            return default_nation_entry();
        return available_nations[offset % available_nations.length];
    }

    function opposing_nation_entry(excludeNationId, offset) {
        if (!available_nations || available_nations.length === 0)
            return default_nation_entry();
        for (let k = 0; k < available_nations.length; k++) {
            let candidate = available_nations[(offset + k) % available_nations.length];
            if (candidate.id !== excludeNationId)
                return candidate;
        }
        return nation_entry_at(offset);
    }

    property string preferred_human_nation: ""
    property string preferred_human_commander: ""

    function nation_entry_by_id(nationId) {
        if (!available_nations)
            return null;
        for (let i = 0; i < available_nations.length; i++) {
            if (available_nations[i].id === nationId)
                return available_nations[i];
        }
        return null;
    }

    function commander_entry_by_troop(nationId, troop) {
        let commanders = commanders_for_nation(nationId);
        for (let i = 0; i < commanders.length; i++) {
            if (commanders[i].troop === troop)
                return commanders[i];
        }
        return commanders.length > 0 ? commanders[0] : null;
    }

    function apply_human_preference() {
        if (root.preferred_human_nation === "")
            return;
        let nation = nation_entry_by_id(root.preferred_human_nation);
        if (!nation)
            return;
        for (let i = 0; i < players_model.count; i++) {
            if (!players_model.get(i).isHuman)
                continue;
            players_model.setProperty(i, "nationId", nation.id);
            players_model.setProperty(i, "nationName", nation.name);
            let commander = commander_entry_by_troop(nation.id, root.preferred_human_commander);
            if (commander)
                apply_commander(i, commander);
            let usedColors = used_player_colors(i);
            set_player_color(i, preferred_color_index(nation.id, usedColors));
            let humanTeam = players_model.get(i).team_id;
            for (let r = 0; r < players_model.count; r++) {
                if (r === i || players_model.get(r).isHuman)
                    continue;
                if (players_model.get(r).team_id !== humanTeam && players_model.get(r).nationId === nation.id) {
                    let rival = opposing_nation_entry(nation.id, r);
                    players_model.setProperty(r, "nationId", rival.id);
                    players_model.setProperty(r, "nationName", rival.name);
                    let rivalCmd = least_used_commander_entry(rival.id, r);
                    if (rivalCmd)
                        apply_commander(r, rivalCmd);
                    if (!players_model.get(r).colorPicked)
                        set_player_color(r, preferred_color_index(rival.id, used_player_colors(r)));
                }
            }
            enforce_city_nations();
            update_validation_error();
            refresh_map_preview();
            return;
        }
    }

    function prefer_human_commander(nationId, troop) {
        root.preferred_human_nation = nationId || "";
        root.preferred_human_commander = troop || "";
        apply_human_preference();
    }

    function refresh_commander_dossier() {
        for (let i = 0; i < players_model.count; i++) {
            let p = players_model.get(i);
            if (!p.isHuman)
                continue;
            human_nation_name = p.nationName || "";
            human_commander_name = p.commanderName || "";
            human_commander_role = p.commanderRole || "";
            human_commander_bonus = p.commanderBonus || "";
            human_commander_aura = p.commanderAura || "";
            human_commander_rally = p.commanderRally || "";
            return;
        }
        human_nation_name = "";
        human_commander_name = "";
        human_commander_role = "";
        human_commander_bonus = "";
        human_commander_aura = "";
        human_commander_rally = "";
    }

    function distinct_team_count() {
        let teams = new Set();
        for (let i = 0; i < players_model.count; i++) {
            let p = players_model.get(i);
            if (p.isEnabled)
                teams.add(p.team_id);
        }
        return teams.size;
    }

    function has_minimum_distinct_teams() {
        return enabled_player_count() >= 2 && distinct_team_count() >= 2;
    }

    function map_is_solo_playable(mapData) {
        let solo = value_for(mapData, "soloPlayable");
        return solo === true || String(solo) === "true";
    }

    function enabled_player_count() {
        let enabledCount = 0;
        for (let i = 0; i < players_model.count; i++) {
            if (players_model.get(i).isEnabled)
                enabledCount++;
        }
        return enabledCount;
    }

    function can_start() {
        let enabledCount = enabled_player_count();
        if (enabledCount < 1)
            return false;
        if (map_bases.length > 0 && !every_seat_has_a_base())
            return false;
        if (enabledCount < 2)
            return map_is_solo_playable(selected_map_data);
        return has_minimum_distinct_teams();
    }

    function update_validation_error() {
        roster_revision++;
        refresh_commander_dossier();
        let enabledCount = enabled_player_count();
        let soloPlayable = map_is_solo_playable(selected_map_data);
        if (enabledCount < 1)
            validation_error = qsTr("Need at least 1 enabled player to start");
        else if (enabledCount < 2 && !soloPlayable)
            validation_error = qsTr("Need at least 2 enabled players to start");
        else if (enabledCount >= 2 && !has_minimum_distinct_teams())
            validation_error = qsTr("At least two teams must be selected to start a match");
        else if (map_bases.length > 0 && enabledCount > map_bases.length)
            validation_error = qsTr("This battlefield only has %1 starting bases").arg(map_bases.length);
        else if (map_bases.length > 0 && !every_seat_has_a_base())
            validation_error = qsTr("Every player in play needs a starting base");
        else
            validation_error = "";
    }

    function field(obj, key) {
        return (obj && obj[key] !== undefined) ? String(obj[key]) : "";
    }

    function nation_emblem_for(nationId) {
        if (!nationId || !Theme.nationEmblems)
            return "";
        let emblem = Theme.nationEmblems[nationId];
        if (emblem === undefined || emblem === null)
            return "";
        return String(emblem);
    }

    function get_map_data(index) {
        if (!maps_model || index < 0 || index >= (maps_model.length || list.count))
            return null;
        let m = (maps_model.length !== undefined) ? maps_model[index] : null;
        if (m && m.get)
            return m.get(index);
        return m;
    }

    function value_for(obj, key) {
        if (!obj)
            return undefined;
        if (obj[key] !== undefined)
            return obj[key];
        if (obj.get !== undefined) {
            try {
                return obj.get(key);
            } catch (e) {
            }
        }
        return undefined;
    }

    function variant_list_to_array(value) {
        if (!value)
            return [];
        if (Array.isArray(value))
            return value;
        let result = [];
        if (typeof value.length === "number") {
            for (let i = 0; i < value.length; i++)
                result.push(value[i]);
            return result;
        }
        if (typeof value.count === "number") {
            for (let j = 0; j < value.count; j++) {
                if (value.get !== undefined)
                    result.push(value.get(j));
                else
                    result.push(value[j]);
            }
            return result;
        }
        return [];
    }

    function player_ids_for_map(mapData) {
        let ids = variant_list_to_array(value_for(mapData, "player_ids"));
        if (ids.length > 0)
            return ids.map(function (id) {
                    return Number(id);
                });
        let count = Number(value_for(mapData, "playerCount") || 0);
        for (let i = 1; i <= count; i++)
            ids.push(i);
        return ids;
    }

    function refresh_map_bases() {
        if (selected_map_path !== "" && typeof game !== "undefined" && game.setup && game.setup.map_bases)
            map_bases = variant_list_to_array(game.setup.map_bases(selected_map_path));
        else
            map_bases = [];
    }

    function base_entry(key) {
        let wanted = String(key || "");
        if (wanted === "")
            return null;
        for (let i = 0; i < map_bases.length; i++) {
            if (String(map_bases[i].key) === wanted)
                return map_bases[i];
        }
        return null;
    }

    function base_name_for(key) {
        let entry = base_entry(key);
        return entry ? String(entry.name) : "";
    }

    function roster_index_for_base(key, exceptIndex) {
        let wanted = String(key || "");
        if (wanted === "")
            return -1;
        for (let i = 0; i < players_model.count; i++) {
            if (i === exceptIndex)
                continue;
            if (String(players_model.get(i).baseKey || "") === wanted)
                return i;
        }
        return -1;
    }

    function free_base_for(playerId, exceptIndex) {
        let freeBases = [];
        for (let k = 0; k < map_bases.length; k++) {
            if (roster_index_for_base(map_bases[k].key, exceptIndex) === -1)
                freeBases.push(map_bases[k]);
        }
        if (freeBases.length === 0)
            return "";
        if (exceptIndex >= 0 && exceptIndex < players_model.count) {
            let myTeam = players_model.get(exceptIndex).team_id;
            let enemyBases = [];
            let allyBases = [];
            for (let s = 0; s < players_model.count; s++) {
                if (s === exceptIndex || !players_model.get(s).isEnabled)
                    continue;
                let claimed = base_entry(players_model.get(s).baseKey);
                if (!claimed)
                    continue;
                if (players_model.get(s).team_id !== myTeam)
                    enemyBases.push(claimed);
                else
                    allyBases.push(claimed);
            }
            if (enemyBases.length > 0) {
                let bestKey = "";
                let bestScore = -1e9;
                for (let f = 0; f < freeBases.length; f++) {
                    let cand = freeBases[f];
                    let cx = Number(cand.previewX !== undefined ? cand.previewX : 0.5);
                    let cy = Number(cand.previewY !== undefined ? cand.previewY : 0.5);
                    let minEnemyD2 = 1e9;
                    for (let e = 0; e < enemyBases.length; e++) {
                        let dx = cx - Number(enemyBases[e].previewX !== undefined ? enemyBases[e].previewX : 0.5);
                        let dy = cy - Number(enemyBases[e].previewY !== undefined ? enemyBases[e].previewY : 0.5);
                        minEnemyD2 = Math.min(minEnemyD2, dx * dx + dy * dy);
                    }
                    let allyPenalty = 0;
                    for (let a = 0; a < allyBases.length; a++) {
                        let adx = cx - Number(allyBases[a].previewX !== undefined ? allyBases[a].previewX : 0.5);
                        let ady = cy - Number(allyBases[a].previewY !== undefined ? allyBases[a].previewY : 0.5);
                        allyPenalty += (adx * adx + ady * ady) * 0.25;
                    }
                    let score = minEnemyD2 - allyPenalty;
                    if (score > bestScore) {
                        bestScore = score;
                        bestKey = String(cand.key);
                    }
                }
                if (bestKey !== "")
                    return bestKey;
            }
        }
        for (let i = 0; i < freeBases.length; i++) {
            if (Number(freeBases[i].defaultPlayerId) === Number(playerId))
                return String(freeBases[i].key);
        }
        return String(freeBases[0].key);
    }

    function apply_base(index, key) {
        players_model.setProperty(index, "baseKey", String(key || ""));
        players_model.setProperty(index, "baseName", base_name_for(key));
    }

    function set_player_base(index, key) {
        if (index < 0 || index >= players_model.count)
            return;
        let wanted = String(key || "");
        if (base_entry(wanted) === null)
            return;
        let previous = String(players_model.get(index).baseKey || "");
        if (wanted === previous)
            return;
        let holder = roster_index_for_base(wanted, index);
        apply_base(index, wanted);
        if (holder >= 0)
            apply_base(holder, previous);
        update_validation_error();
        refresh_map_preview();
    }

    function cycle_player_base(index) {
        if (index < 0 || index >= players_model.count || map_bases.length === 0)
            return;
        let current = String(players_model.get(index).baseKey || "");
        let start = 0;
        for (let i = 0; i < map_bases.length; i++) {
            if (String(map_bases[i].key) === current) {
                start = i;
                break;
            }
        }
        for (let step = 1; step <= map_bases.length; step++) {
            let candidate = map_bases[(start + step) % map_bases.length];
            if (roster_index_for_base(candidate.key, index) === -1) {
                set_player_base(index, String(candidate.key));
                return;
            }
        }
    }

    function reseat_bases() {
        let claimed = [];
        for (let i = 0; i < players_model.count; i++) {
            let key = String(players_model.get(i).baseKey || "");
            if (key !== "" && base_entry(key) !== null && claimed.indexOf(key) === -1) {
                claimed.push(key);
                players_model.setProperty(i, "baseName", base_name_for(key));
                continue;
            }
            apply_base(i, "");
        }
        for (let j = 0; j < players_model.count; j++) {
            if (String(players_model.get(j).baseKey || "") !== "")
                continue;
            apply_base(j, free_base_for(players_model.get(j).player_id, j));
        }
    }

    function base_owner_map() {
        let owners = {};
        for (let i = 0; i < players_model.count; i++) {
            let p = players_model.get(i);
            let key = String(p.baseKey || "");
            if (key === "" || !p.isEnabled)
                continue;
            owners[key] = {
                "colorHex": p.colorHex,
                "owner": p.playerName,
                "nationId": p.nationId,
                "nationName": p.nationName
            };
        }
        return owners;
    }

    function focused_seat_base() {
        if (focused_player_index < 0 || focused_player_index >= players_model.count)
            return "";
        let seat = players_model.get(focused_player_index);
        if (!seat.isEnabled)
            return "";
        return String(seat.baseKey || "");
    }

    function focused_seat_summary() {
        if (focused_player_index < 0 || focused_player_index >= players_model.count)
            return null;
        let seat = players_model.get(focused_player_index);
        if (!seat.isEnabled)
            return null;
        return {
            "colorHex": seat.colorHex,
            "owner": seat.playerName,
            "nationId": seat.nationId,
            "nationName": seat.nationName
        };
    }

    function focus_player(index) {
        if (index < 0 || index >= players_model.count)
            return;
        if (!players_model.get(index).isEnabled)
            return;
        focused_player_index = index;
        roster_revision++;
    }

    function first_enabled_seat() {
        for (let i = 0; i < players_model.count; i++) {
            if (players_model.get(i).isEnabled)
                return i;
        }
        return -1;
    }

    function ensure_focus_is_seated() {
        if (focused_player_index >= 0 && focused_player_index < players_model.count && players_model.get(focused_player_index).isEnabled)
            return;
        focused_player_index = Math.max(0, first_enabled_seat());
    }

    function claim_base(key) {
        ensure_focus_is_seated();
        if (focused_player_index < 0 || focused_player_index >= players_model.count)
            return;
        if (!players_model.get(focused_player_index).isEnabled)
            return;
        set_player_base(focused_player_index, key);
    }

    function every_seat_has_a_base() {
        for (let i = 0; i < players_model.count; i++) {
            let p = players_model.get(i);
            if (p.isEnabled && String(p.baseKey || "") === "")
                return false;
        }
        return true;
    }

    function refresh_map_preview() {
        roster_revision++;
        Qt.callLater(root.push_preview_configs);
    }

    function push_preview_configs() {
        if (map_preview && map_preview.refresh_preview)
            map_preview.player_configs = get_player_configs();
    }

    function select_map(index) {
        if (index < 0 || index >= list.count) {
            selected_map_index = -1;
            selected_map_data = null;
            selected_map_path = "";
            map_slots = [];
            map_bases = [];
            players_model.clear();
            update_validation_error();
            return;
        }
        selected_map_index = index;
        selected_map_data = get_map_data(index);
        selected_map_path = selected_map_data ? (selected_map_data.path || selected_map_data.file || "") : "";
        let carried = snapshot_roster();
        map_slots = player_ids_for_map(selected_map_data);
        refresh_map_bases();
        if (carried.length > 0)
            carry_players(selected_map_data, carried);
        else
            initialize_players(selected_map_data);
    }

    readonly property var roster_roles: ["player_id", "playerName", "colorIndex", "colorHex", "colorName", "colorPicked", "team_id", "teamIcon", "nationId", "nationName", "commanderTroop", "commanderName", "commanderRole", "commanderBonus", "commanderAura", "commanderRally", "isHuman", "isEnabled", "difficulty", "baseKey", "baseName"]

    function snapshot_roster() {
        let rows = [];
        for (let i = 0; i < players_model.count; i++) {
            let seat = players_model.get(i);
            let row = {};
            for (let r = 0; r < roster_roles.length; r++)
                row[roster_roles[r]] = seat[roster_roles[r]];
            rows.push(row);
        }
        return rows;
    }

    function carry_players(mapData, rows) {
        let playerIds = map_slots.map(function (id) {
                return Number(id);
            });
        let human = null;
        let cpus = [];
        for (let i = 0; i < rows.length; i++) {
            if (rows[i].isHuman && human === null)
                human = rows[i];
            else if (!rows[i].isHuman)
                cpus.push(rows[i]);
        }
        if (!mapData || playerIds.length === 0 || human === null) {
            initialize_players(mapData);
            return;
        }
        cpus = cpus.slice(0, playerIds.length - 1);
        let seats = [human].concat(cpus);
        let used = [];
        let ids = [];
        for (let k = 0; k < seats.length; k++) {
            let wanted = Number(seats[k].player_id);
            let keep = playerIds.indexOf(wanted) !== -1 && used.indexOf(wanted) === -1;
            ids.push(keep ? wanted : -1);
            if (keep)
                used.push(wanted);
        }
        for (let m = 0; m < seats.length; m++) {
            if (ids[m] !== -1)
                continue;
            for (let n = 0; n < playerIds.length; n++) {
                if (used.indexOf(playerIds[n]) === -1) {
                    ids[m] = playerIds[n];
                    used.push(playerIds[n]);
                    break;
                }
            }
        }
        let teamCount = Math.max(2, Math.min(8, seats.length));
        players_model.clear();
        focused_player_index = 0;
        for (let s = 0; s < seats.length; s++) {
            let row = Object.assign({}, seats[s]);
            let team = Math.max(0, Math.min(teamCount - 1, Number(row.team_id || 0)));
            row.player_id = ids[s];
            if (!row.isHuman)
                row.playerName = qsTr("CPU %1").arg(Design.Numerals.roman(ids[s]));
            row.team_id = team;
            row.teamIcon = Theme.teamIcons[team + 1];
            row.baseKey = "";
            row.baseName = "";
            players_model.append(row);
        }
        if (typeof game !== "undefined" && Number(game.selected_player_id) !== ids[0])
            game.selected_player_id = ids[0];
        if (players_model.count === 1 && playerIds.length > 1)
            add_cpu();
        enforce_city_nations();
        ensure_focus_is_seated();
        reseat_bases();
        refresh_commander_dossier();
        roster_revision++;
        update_validation_error();
        refresh_map_preview();
    }

    function initialize_players(mapData) {
        players_model.clear();
        focused_player_index = 0;
        let playerIds = map_slots;
        if (!mapData || playerIds.length === 0) {
            update_validation_error();
            refresh_map_preview();
            return;
        }
        let requestedPlayerId = (typeof game !== "undefined") ? Number(game.selected_player_id) : Number(playerIds[0]);
        let humanPlayerId = playerIds.indexOf(requestedPlayerId) !== -1 ? requestedPlayerId : Number(playerIds[0]);
        let defaultNation = nation_entry_at(0);
        let defaultCommander = default_commander_entry(defaultNation.id);
        let humanColorIdx = preferred_color_index(defaultNation.id, []);
        let humanColor = player_color(humanColorIdx);
        players_model.append({
                "player_id": humanPlayerId,
                "playerName": qsTr("You"),
                "colorIndex": humanColorIdx,
                "colorHex": humanColor.hex,
                "colorName": humanColor.name,
                "colorPicked": false,
                "team_id": 0,
                "teamIcon": Theme.teamIcons[1],
                "nationId": defaultNation.id,
                "nationName": defaultNation.name,
                "commanderTroop": defaultCommander.troop,
                "commanderName": defaultCommander.display_name,
                "commanderRole": commander_field(defaultCommander, "battlefield_role"),
                "commanderBonus": commander_field(defaultCommander, "bonus_summary"),
                "commanderAura": commander_field(defaultCommander, "passive_aura"),
                "commanderRally": commander_field(defaultCommander, "rally_ability"),
                "isHuman": true,
                "isEnabled": true,
                "difficulty": root.default_difficulty(),
                "baseKey": "",
                "baseName": ""
            });
        apply_human_preference();
        if (playerIds.length > 1)
            add_cpu();
        enforce_city_nations();
        reseat_bases();
        update_validation_error();
        refresh_map_preview();
    }

    function add_cpu() {
        if (!selected_map_data || map_slots.length === 0)
            return;
        if (players_model.count >= map_slots.length)
            return;
        let usedIds = [];
        for (let i = 0; i < players_model.count; i++)
            usedIds.push(players_model.get(i).player_id);
        let nextId = -1;
        for (let j = 0; j < map_slots.length; j++) {
            if (usedIds.indexOf(Number(map_slots[j])) === -1) {
                nextId = Number(map_slots[j]);
                break;
            }
        }
        if (nextId === -1)
            return;
        let teamSizes = [0, 0];
        for (let t = 0; t < players_model.count; t++) {
            let seatTeam = players_model.get(t).team_id;
            if (seatTeam === 0 || seatTeam === 1)
                teamSizes[seatTeam]++;
        }
        let defaultTeamId = players_model.count > 0 && teamSizes[0] < teamSizes[1] ? 0 : (players_model.count > 0 ? 1 : 0);
        let rivalNationId = "";
        for (let p = 0; p < players_model.count; p++) {
            if (players_model.get(p).team_id !== defaultTeamId) {
                rivalNationId = players_model.get(p).nationId;
                break;
            }
        }
        let defaultNation = rivalNationId !== "" ? opposing_nation_entry(rivalNationId, players_model.count) : nation_entry_at(players_model.count);
        let colorIdx = preferred_color_index(defaultNation.id, used_player_colors(-1));
        let color = player_color(colorIdx);
        let defaultCommander = least_used_commander_entry(defaultNation.id, -1);
        players_model.append({
                "player_id": nextId,
                "playerName": qsTr("CPU %1").arg(Design.Numerals.roman(nextId)),
                "colorIndex": colorIdx,
                "colorHex": color.hex,
                "colorName": color.name,
                "colorPicked": false,
                "team_id": defaultTeamId,
                "teamIcon": Theme.teamIcons[defaultTeamId + 1],
                "nationId": defaultNation.id,
                "nationName": defaultNation.name,
                "commanderTroop": defaultCommander.troop,
                "commanderName": defaultCommander.display_name,
                "commanderRole": commander_field(defaultCommander, "battlefield_role"),
                "commanderBonus": commander_field(defaultCommander, "bonus_summary"),
                "commanderAura": commander_field(defaultCommander, "passive_aura"),
                "commanderRally": commander_field(defaultCommander, "rally_ability"),
                "isHuman": false,
                "isEnabled": true,
                "difficulty": root.default_difficulty(),
                "baseKey": "",
                "baseName": ""
            });
        enforce_city_nations();
        reseat_bases();
        update_validation_error();
        refresh_map_preview();
    }

    function remove_player(index) {
        if (index < 0 || index >= players_model.count)
            return;
        let p = players_model.get(index);
        if (p.isHuman)
            return;
        players_model.remove(index);
        ensure_focus_is_seated();
        reseat_bases();
        update_validation_error();
        refresh_map_preview();
    }

    function used_player_colors(exceptIndex) {
        let usedColors = [];
        for (let i = 0; i < players_model.count; i++) {
            if (i !== exceptIndex)
                usedColors.push(players_model.get(i).colorIndex);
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
        if (index < 0 || index >= players_model.count)
            return;
        let usedColors = used_player_colors(index);
        let count = Math.max(Theme.playerColors.length, players_model.count);
        let newIdx = (players_model.get(index).colorIndex + 1) % count;
        while (usedColors.includes(newIdx))
            newIdx = (newIdx + 1) % count;
        players_model.setProperty(index, "colorPicked", true);
        set_player_color(index, newIdx);
    }

    function set_player_color(index, colorIdx) {
        let count = Math.max(Theme.playerColors.length, players_model.count);
        if (index < 0 || index >= players_model.count || !Number.isInteger(colorIdx) || colorIdx < 0 || colorIdx >= count || used_player_colors(index).includes(colorIdx))
            return;
        let color = player_color(colorIdx);
        players_model.setProperty(index, "colorIndex", colorIdx);
        players_model.setProperty(index, "colorHex", color.hex);
        players_model.setProperty(index, "colorName", color.name);
        roster_revision++;
        refresh_map_preview();
    }

    function preferred_color_index(nationId, usedColors) {
        let preferred = nation_colors[nationId] || [];
        for (let i = 0; i < preferred.length; i++) {
            if (usedColors.indexOf(preferred[i]) === -1)
                return preferred[i];
        }
        let colorIdx = 0;
        while (usedColors.includes(colorIdx))
            colorIdx++;
        return colorIdx;
    }

    function default_difficulty() {
        return (typeof game !== "undefined" && game.setup) ? game.setup.preferred_difficulty : DifficultyCatalog.defaultId;
    }

    function cycle_player_difficulty(index) {
        if (index < 0 || index >= players_model.count)
            return;
        let seat = players_model.get(index);
        if (seat.isHuman)
            return;
        let entries = DifficultyCatalog.entries;
        let current = String(seat.difficulty || DifficultyCatalog.defaultId);
        let at = 0;
        for (let i = 0; i < entries.length; i++) {
            if (entries[i].id === current) {
                at = i;
                break;
            }
        }
        let next = entries[(at + 1) % entries.length].id;
        players_model.setProperty(index, "difficulty", next);
        roster_revision++;
        if (typeof game !== "undefined" && game.setup)
            game.setup.preferred_difficulty = next;
    }

    function cycle_player_team(index) {
        if (index < 0 || index >= players_model.count)
            return;
        let p = players_model.get(index);
        let teamCount = Math.max(2, Math.min(8, players_model.count));
        let newTeamId = (p.team_id + 1) % teamCount;
        players_model.setProperty(index, "team_id", newTeamId);
        players_model.setProperty(index, "teamIcon", Theme.teamIcons[newTeamId + 1]);
        update_validation_error();
        refresh_map_preview();
    }

    function city_nation_for(playerId) {
        let cities = value_for(selected_map_data, "city_nations");
        if (!cities)
            return "";
        let nation = cities[String(playerId)];
        return nation ? String(nation) : "";
    }

    // A side the map hands an authored city keeps that city's nation, so new
    // homes and temples match the streets around them.
    function enforce_city_nations() {
        for (let i = 0; i < players_model.count; i++) {
            let p = players_model.get(i);
            let wanted = city_nation_for(p.player_id);
            if (wanted === "" || p.nationId === wanted)
                continue;
            let nation = nation_entry_by_id(wanted);
            if (!nation)
                continue;
            players_model.setProperty(i, "nationId", nation.id);
            players_model.setProperty(i, "nationName", nation.name);
            apply_commander(i, least_used_commander_entry(nation.id, i));
            let usedColors = used_player_colors(i);
            if (usedColors.indexOf(p.colorIndex) !== -1)
                set_player_color(i, preferred_color_index(nation.id, usedColors));
        }
    }

    function cycle_player_nation(index) {
        if (index < 0 || index >= players_model.count)
            return;
        if (city_nation_for(players_model.get(index).player_id) !== "")
            return;
        if (!available_nations || available_nations.length === 0)
            return;
        let p = players_model.get(index);
        let currentId = p.nationId || available_nations[0].id;
        let nextIndex = 0;
        for (let i = 0; i < available_nations.length; i++) {
            if (available_nations[i].id === currentId) {
                nextIndex = (i + 1) % available_nations.length;
                break;
            }
        }
        let nextNation = available_nations[nextIndex];
        let nextCommander = least_used_commander_entry(nextNation.id, index);
        players_model.setProperty(index, "nationId", nextNation.id);
        players_model.setProperty(index, "nationName", nextNation.name);
        apply_commander(index, nextCommander);
        let usedColors = used_player_colors(index);
        if (usedColors.indexOf(p.colorIndex) !== -1)
            set_player_color(index, preferred_color_index(nextNation.id, usedColors));
        refresh_map_preview();
    }

    function apply_commander(index, entry) {
        players_model.setProperty(index, "commanderTroop", commander_field(entry, "troop"));
        players_model.setProperty(index, "commanderName", commander_field(entry, "display_name"));
        players_model.setProperty(index, "commanderRole", commander_field(entry, "battlefield_role"));
        players_model.setProperty(index, "commanderBonus", commander_field(entry, "bonus_summary"));
        players_model.setProperty(index, "commanderAura", commander_field(entry, "passive_aura"));
        players_model.setProperty(index, "commanderRally", commander_field(entry, "rally_ability"));
        refresh_commander_dossier();
    }

    function cycle_player_commander(index) {
        if (index < 0 || index >= players_model.count)
            return;
        let p = players_model.get(index);
        let commanders = commanders_for_nation(p.nationId);
        if (commanders.length === 0)
            return;
        let currentTroop = p.commanderTroop || commanders[0].troop;
        let nextIndex = 0;
        for (let i = 0; i < commanders.length; i++) {
            if (commanders[i].troop === currentTroop) {
                nextIndex = (i + 1) % commanders.length;
                break;
            }
        }
        apply_commander(index, commanders[nextIndex]);
        refresh_map_preview();
    }

    function cycle_human_slot() {
        if (map_slots.length < 2 || players_model.count === 0)
            return;
        let humanIndex = -1;
        for (let i = 0; i < players_model.count; i++) {
            if (players_model.get(i).isHuman) {
                humanIndex = i;
                break;
            }
        }
        if (humanIndex < 0)
            return;
        let humanId = players_model.get(humanIndex).player_id;
        let slotIndex = map_slots.indexOf(humanId);
        let nextId = Number(map_slots[(slotIndex + 1) % map_slots.length]);
        if (nextId === humanId)
            return;
        let occupantIndex = -1;
        for (let j = 0; j < players_model.count; j++) {
            if (players_model.get(j).player_id === nextId) {
                occupantIndex = j;
                break;
            }
        }
        if (occupantIndex >= 0) {
            let humanBase = String(players_model.get(humanIndex).baseKey || "");
            let occupantBase = String(players_model.get(occupantIndex).baseKey || "");
            players_model.setProperty(occupantIndex, "player_id", humanId);
            players_model.setProperty(occupantIndex, "playerName", qsTr("CPU %1").arg(Design.Numerals.roman(humanId)));
            apply_base(occupantIndex, humanBase);
            apply_base(humanIndex, occupantBase);
        }
        players_model.setProperty(humanIndex, "player_id", nextId);
        if (typeof game !== "undefined")
            game.selected_player_id = nextId;
        enforce_city_nations();
        update_validation_error();
        refresh_map_preview();
    }

    function toggle_player_enabled(index) {
        if (index < 0 || index >= players_model.count)
            return;
        let p = players_model.get(index);
        players_model.setProperty(index, "isEnabled", !p.isEnabled);
        ensure_focus_is_seated();
        update_validation_error();
        refresh_map_preview();
    }

    function treasury_label(gold) {
        return qsTr("%1 gold").arg(gold);
    }

    function cycle_treasury() {
        const tiers = [250, 500, 1000, 2000];
        let next = tiers[0];
        for (let i = 0; i < tiers.length; i++) {
            if (tiers[i] === root.starting_gold) {
                next = tiers[(i + 1) % tiers.length];
                break;
            }
        }
        if (typeof game !== 'undefined' && game.setup)
            game.setup.starting_gold = next;
    }

    function get_player_configs() {
        let configs = [];
        for (let i = 0; i < players_model.count; i++) {
            let p = players_model.get(i);
            if (!p.isEnabled)
                continue;
            configs.push({
                    "player_id": p.player_id,
                    "colorHex": p.colorHex,
                    "team_id": p.team_id + 1,
                    "nationId": p.nationId,
                    "commanderTroop": p.commanderTroop,
                    "isHuman": p.isHuman,
                    "difficulty": p.isHuman ? "" : String(p.difficulty || DifficultyCatalog.defaultId),
                    "baseKey": p.baseKey || ""
                });
        }
        return configs;
    }

    function accept_selection() {
        if (selected_map_index < 0 || !selected_map_path)
            return;
        if (!can_start()) {
            update_validation_error();
            return;
        }
        validation_error = "";
        root.map_chosen(selected_map_path, get_player_configs());
    }

    function can_observe() {
        return root.has_selection && map_slots.length >= 2;
    }

    function observe_selection() {
        if (!can_observe())
            return;
        validation_error = "";
        root.observe_requested(selected_map_path);
    }

    Component.onCompleted: refresh_available_nations()
    anchors.fill: parent
    focus: true
    onVisibleChanged: {
        if (visible) {
            root.focus = true;
            select_map(-1);
            refresh_available_nations();
            if (typeof game !== "undefined" && game.setup.start_loading_maps)
                game.setup.start_loading_maps();
        }
    }
    Keys.onPressed: function (event) {
        if (!visible)
            return;
        if (event.key === Qt.Key_Escape) {
            root.cancelled();
            event.accepted = true;
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            accept_selection();
            event.accepted = true;
        } else if (event.key === Qt.Key_Down) {
            if (list.count > 0)
                list.currentIndex = Math.min(list.currentIndex + 1, list.count - 1);
            event.accepted = true;
        } else if (event.key === Qt.Key_Up) {
            if (list.count > 0)
                list.currentIndex = Math.max(list.currentIndex - 1, 0);
            event.accepted = true;
        }
    }

    ListModel {
        id: players_model
    }

    Design.IronScreenBackdrop {
        art: StyleGuide.backdrops[1]
    }

    Design.IronScreenFrame {
        id: container

        width: Math.min(parent.width - Design.Metrics.space24 * 2, Design.A11y.scaled(1560))
        height: Math.min(parent.height - Design.Metrics.space24 * 2, Design.A11y.scaled(980))
        anchors.centerIn: parent
        accessibleName: qsTr("Skirmish")

        ColumnLayout {
            anchors.fill: parent
            spacing: Design.Metrics.space16

            Design.IronScreenHeader {
                Layout.fillWidth: true
                eyebrow: qsTr("WAR TABLE · CUSTOM BATTLE")
                title: qsTr("Skirmish")
                subtitle: qsTr("Pick a battlefield, then set the colours, nations and commanders that take the field.")

                StyledButton {
                    button_style: "secondary"
                    uiSound: "none"
                    text: qsTr("← Back")
                    onClicked: root.cancelled()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Theme.spacingLarge

                Rectangle {
                    id: maps_panel

                    Layout.preferredWidth: Math.max(360, container.width * 0.285)
                    Layout.fillHeight: true
                    radius: Design.Metrics.radiusMedium
                    color: Design.Theme.panelIron
                    border.color: Design.Theme.borderSubtle
                    border.width: 1

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Theme.spacingMedium
                        spacing: Theme.spacingSmall

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: Theme.spacingSmall

                            Label {
                                text: qsTr("Battlefields")
                                color: Design.Theme.textPrimary
                                font.pixelSize: Design.Typography.subheading
                                font.bold: true
                                font.family: Design.Typography.displayFamily
                            }

                            Item {
                                Layout.fillWidth: true
                            }

                            Text {
                                text: qsTr("Loading maps...")
                                visible: maps_loading && list.count > 0
                                color: Design.Theme.textSecondary
                                font.pixelSize: Design.Typography.caption
                            }

                            Design.IronBadge {
                                text: Design.Numerals.grouped(list.count)
                                visible: list.count > 0
                            }
                        }

                        Rectangle {
                            id: list_frame

                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            color: Design.Theme.backgroundRaised
                            radius: Design.Metrics.radiusSmall
                            border.color: Design.Theme.borderSubtle
                            border.width: 1
                            clip: true

                            ListView {
                                id: list

                                anchors.fill: parent
                                anchors.margins: Theme.spacingSmall
                                model: maps_model
                                spacing: Theme.spacingSmall
                                currentIndex: (count > 0 ? 0 : -1)
                                keyNavigationWraps: false
                                boundsBehavior: Flickable.StopAtBounds
                                visible: count > 0
                                onCurrentIndexChanged: {
                                    if (currentIndex >= 0)
                                        list.positionViewAtIndex(currentIndex, ListView.Contain);
                                    select_map(currentIndex);
                                }

                                ScrollBar.vertical: Design.IronScrollBar {
                                    id: map_list_scroll_bar
                                }

                                delegate: Rectangle {
                                    id: map_card

                                    readonly property bool current: index === list.currentIndex
                                    readonly property int slot_count: Number((typeof playerCount !== "undefined") ? playerCount : ((modelData && modelData.playerCount !== undefined) ? modelData.playerCount : 0))

                                    width: list.width - (map_list_scroll_bar.overflowing ? map_list_scroll_bar.thickness + Theme.spacingTiny : 0)
                                    height: 84
                                    radius: Design.Metrics.radiusSmall
                                    clip: true
                                    color: Design.Theme.rowColor(map_card.current, map_mouse.containsMouse)
                                    border.width: 1
                                    border.color: Design.Theme.rowEdge(map_card.current, map_mouse.containsMouse)

                                    Rectangle {
                                        width: map_card.current ? 4 : 2
                                        anchors.left: parent.left
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        color: map_card.current ? Design.Theme.accent : "transparent"

                                        Behavior on width  {
                                            NumberAnimation {
                                                duration: Theme.animFast
                                            }
                                        }
                                    }

                                    Rectangle {
                                        id: thumb_wrap

                                        width: 92
                                        height: 64
                                        radius: Design.Metrics.radiusSmall
                                        color: Design.Theme.panelIron
                                        border.color: Design.Theme.borderStrong
                                        border.width: 1
                                        clip: true

                                        anchors {
                                            left: parent.left
                                            leftMargin: Theme.spacingSmall
                                            verticalCenter: parent.verticalCenter
                                        }

                                        Image {
                                            id: thumb_image

                                            anchors.fill: parent
                                            source: map_thumbnails.source_for((typeof thumbnail !== "undefined") ? thumbnail : ((modelData && modelData.thumbnail) ? modelData.thumbnail : ""), (typeof path !== "undefined") ? String(path) : ((modelData && modelData.path) ? String(modelData.path) : ""))
                                            asynchronous: true
                                            fillMode: Image.PreserveAspectCrop
                                            visible: status === Image.Ready
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            visible: !thumb_image.visible
                                            text: Design.Icons.map
                                            font.pixelSize: Design.Typography.glyphSmall
                                            color: map_card.current ? Design.Theme.focus : Design.Theme.textDisabled
                                        }
                                    }

                                    Item {
                                        anchors {
                                            left: thumb_wrap.right
                                            right: parent.right
                                            top: parent.top
                                            bottom: parent.bottom
                                            leftMargin: Theme.spacingSmall
                                            rightMargin: Theme.spacingSmall
                                            topMargin: Theme.spacingSmall
                                            bottomMargin: Theme.spacingSmall
                                        }

                                        Text {
                                            id: map_name

                                            text: (typeof name !== "undefined") ? String(name) : (typeof modelData === "string" ? modelData : (modelData && modelData.name ? String(modelData.name) : ""))
                                            color: map_card.current ? Design.Theme.textPrimary : Design.Theme.textPrimary
                                            font.pixelSize: Design.Typography.body
                                            font.bold: true
                                            font.family: Design.Typography.displayFamily
                                            elide: Text.ElideRight

                                            anchors {
                                                top: parent.top
                                                left: parent.left
                                                right: slot_badge.left
                                                rightMargin: Theme.spacingSmall
                                            }
                                        }

                                        Design.IronBadge {
                                            id: slot_badge

                                            text: Design.Icons.population + " " + Design.Numerals.grouped(map_card.slot_count)
                                            tone: map_card.current ? Design.Theme.focus : Design.Theme.textSecondary
                                            visible: map_card.slot_count > 0

                                            anchors {
                                                top: parent.top
                                                right: parent.right
                                            }
                                        }

                                        Text {
                                            text: (typeof description !== "undefined") ? String(description) : (modelData && modelData.description ? String(modelData.description) : "")
                                            color: map_card.current ? Design.Theme.textSecondary : Design.Theme.textSecondary
                                            font.pixelSize: Design.Typography.caption
                                            wrapMode: Text.WordWrap
                                            maximumLineCount: 2
                                            elide: Text.ElideRight

                                            anchors {
                                                left: parent.left
                                                right: parent.right
                                                top: map_name.bottom
                                                bottom: parent.bottom
                                                topMargin: Theme.spacingTiny
                                            }
                                        }
                                    }

                                    MouseArea {
                                        id: map_mouse

                                        anchors.fill: parent
                                        hoverEnabled: true
                                        acceptedButtons: Qt.LeftButton
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            Design.UiSound.activate();
                                            list.currentIndex = index;
                                        }
                                        onDoubleClicked: accept_selection()
                                        onContainsMouseChanged: {
                                            if (containsMouse)
                                                Design.UiSound.hover();
                                        }
                                    }

                                    Behavior on color  {
                                        ColorAnimation {
                                            duration: Theme.animNormal
                                        }
                                    }

                                    Behavior on border.color  {
                                        ColorAnimation {
                                            duration: Theme.animNormal
                                        }
                                    }
                                }
                            }

                            Column {
                                anchors.centerIn: parent
                                spacing: Theme.spacingSmall
                                visible: maps_loading && list.count === 0

                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: Design.Icons.autoGather
                                    font.pixelSize: Design.Typography.glyph
                                    color: Design.Theme.accent

                                    RotationAnimator on rotation  {
                                        from: 0
                                        to: 360
                                        duration: 1500
                                        loops: Animation.Infinite
                                        running: maps_loading
                                    }
                                }

                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: qsTr("Loading maps...")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.label
                                }
                            }

                            Text {
                                anchors.centerIn: parent
                                visible: !maps_loading && list.count === 0
                                text: qsTr("No maps available")
                                color: Design.Theme.textSecondary
                                font.pixelSize: Design.Typography.label
                            }
                        }
                    }
                }

                ColumnLayout {
                    id: right_column

                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: Theme.spacingMedium

                    Rectangle {
                        id: briefing_panel

                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(340, Math.max(190, right_column.height - 270))
                        radius: Design.Metrics.radiusMedium
                        color: Design.Theme.panelIron
                        border.color: Design.Theme.borderSubtle
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: Theme.spacingMedium
                            spacing: Theme.spacingMedium
                            visible: root.has_selection

                            MapPreview {
                                id: map_preview

                                Layout.preferredWidth: Math.min(320, Math.max(200, briefing_panel.height - Theme.spacingMedium * 2))
                                Layout.fillHeight: true
                                map_path: selected_map_path
                                player_configs: get_player_configs()
                                bases: root.map_bases
                                bases_interactive: root.map_bases.length > 1
                                base_owners: roster_revision >= 0 ? root.base_owner_map() : ({})
                                focused_base_key: roster_revision >= 0 ? root.focused_seat_base() : ""
                                placing: roster_revision >= 0 ? root.focused_seat_summary() : null
                                onBase_activated: key => root.claim_base(key)
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                spacing: Theme.spacingSmall

                                Label {
                                    text: field(selected_map_data, "name")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.heading
                                    font.bold: true
                                    font.family: Design.Typography.displayFamily
                                    elide: Text.ElideRight
                                    Layout.fillWidth: true
                                }

                                Label {
                                    text: field(selected_map_data, "description")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.label
                                    wrapMode: Text.WordWrap
                                    maximumLineCount: 4
                                    elide: Text.ElideRight
                                    lineHeight: 1.25
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                }

                                Row {
                                    spacing: Theme.spacingSmall
                                    Layout.fillWidth: true

                                    SkirmishChip {
                                        width: 92
                                        height: implicitHeight
                                        caption: qsTr("Slots")
                                        value: Design.Numerals.grouped(map_slots.length)
                                        tooltip_text: qsTr("Player slots this battlefield was authored for")
                                    }

                                    SkirmishChip {
                                        width: 92
                                        height: implicitHeight
                                        caption: qsTr("In play")
                                        value: Design.Numerals.grouped(roster_revision >= 0 ? enabled_player_count() : 0)
                                        outline: validation_error === "" ? Design.Theme.borderStrong : Design.Theme.danger
                                        tooltip_text: qsTr("Players that will take the field")
                                    }

                                    SkirmishChip {
                                        readonly property int sides: roster_revision >= 0 ? distinct_team_count() : 0

                                        width: 92
                                        height: implicitHeight
                                        caption: qsTr("Sides")
                                        value: Design.Numerals.grouped(sides)
                                        outline: (sides >= 2 || map_is_solo_playable(selected_map_data)) ? Design.Theme.borderStrong : Design.Theme.danger
                                        tooltip_text: qsTr("Distinct teams among the players in play")
                                    }

                                    SkirmishChip {
                                        width: 132
                                        height: implicitHeight
                                        caption: qsTr("Opposition")
                                        value: map_is_solo_playable(selected_map_data) ? qsTr("Built-in foes") : qsTr("Needs a rival")
                                        tooltip_text: map_is_solo_playable(selected_map_data) ? qsTr("This battlefield brings its own enemies, so you can start alone") : qsTr("This battlefield needs at least two opposing players")
                                    }

                                    SkirmishChip {
                                        width: 116
                                        height: implicitHeight
                                        caption: qsTr("Treasury")
                                        value: root.treasury_label(root.starting_gold)
                                        interactive: true
                                        tooltip_text: qsTr("Gold every side starts with — click to change")
                                        onActivated: root.cycle_treasury()
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            anchors.centerIn: parent
                            spacing: Theme.spacingSmall
                            visible: !root.has_selection

                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                text: Design.Icons.map
                                font.pixelSize: Design.Typography.glyph
                                color: Design.Theme.textDisabled
                            }

                            Text {
                                Layout.alignment: Qt.AlignHCenter
                                text: maps_loading ? qsTr("Loading maps...") : qsTr("Select a battlefield to continue")
                                color: Design.Theme.textDisabled
                                font.pixelSize: Design.Typography.label
                                font.italic: true
                            }
                        }
                    }

                    Rectangle {
                        id: roster_panel

                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: Design.Metrics.radiusMedium
                        color: Design.Theme.panelIron
                        border.color: Design.Theme.borderSubtle
                        border.width: 1
                        visible: root.has_selection

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: Theme.spacingMedium
                            spacing: Theme.spacingSmall

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.spacingSmall

                                Label {
                                    text: qsTr("Order of Battle")
                                    color: Design.Theme.textPrimary
                                    font.pixelSize: Design.Typography.subheading
                                    font.bold: true
                                    font.family: Design.Typography.displayFamily
                                }

                                Label {
                                    text: root.map_bases.length > 1 ? qsTr("Click any chip to change it • pick a base on the map for the highlighted seat") : qsTr("Click any chip to change it")
                                    color: Design.Theme.textSecondary
                                    font.pixelSize: Design.Typography.caption
                                    font.italic: true
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                }

                                StyledButton {
                                    id: add_cpu_button

                                    readonly property bool allowed: players_model.count < map_slots.length

                                    text: qsTr("+ Add CPU")
                                    button_style: "small"
                                    blocked: !allowed
                                    disabledReason: qsTr("Every slot on this battlefield is taken")
                                    ToolTip.visible: hovered && allowed
                                    ToolTip.text: qsTr("Add an AI opponent")
                                    ToolTip.delay: Design.Metrics.tooltipDelay
                                    onClicked: add_cpu()
                                }
                            }

                            ListView {
                                id: players_list

                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                model: players_model
                                spacing: Theme.spacingSmall
                                clip: true
                                boundsBehavior: Flickable.StopAtBounds

                                ScrollBar.vertical: ScrollBar {
                                    policy: players_list.contentHeight > players_list.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                                }

                                delegate: Rectangle {
                                    id: player_card

                                    readonly property bool focused: (roster_revision >= 0) && root.focused_player_index === index && model.isEnabled

                                    objectName: "rosterSeatCard"
                                    width: players_list.width - (players_list.ScrollBar.vertical.visible ? Theme.spacingMedium : 0)
                                    height: 84
                                    radius: Design.Metrics.radiusSmall
                                    color: Design.Theme.rowColor(player_card.focused, false)
                                    border.color: player_card.focused ? Design.Theme.accent : (model.isEnabled ? Design.Theme.borderStrong : Design.Theme.borderSubtle)
                                    border.width: player_card.focused ? 2 : 1
                                    opacity: model.isEnabled ? 1 : 0.55
                                    enabled: true

                                    MouseArea {
                                        anchors.fill: parent
                                        acceptedButtons: Qt.LeftButton
                                        onClicked: root.focus_player(index)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.margins: Theme.spacingSmall
                                        spacing: Theme.spacingSmall

                                        Design.IronCheckBox {
                                            checked: model.isEnabled
                                            ToolTip.visible: hovered
                                            ToolTip.text: model.isEnabled ? qsTr("Leave this slot empty") : qsTr("Bring this slot into the battle")
                                            ToolTip.delay: Design.Metrics.tooltipDelay
                                            onToggled: toggle_player_enabled(index)
                                        }

                                        Rectangle {
                                            Layout.preferredWidth: 8
                                            Layout.preferredHeight: player_card.height - Theme.spacingMedium
                                            radius: 4
                                            color: model.colorHex || Design.Theme.textDisabled
                                        }

                                        Label {
                                            Layout.preferredWidth: Theme.spacingMedium
                                            text: player_card.focused ? "▸" : ""
                                            color: Design.Theme.focus
                                            font.pixelSize: Design.Typography.body
                                            font.bold: true
                                            visible: root.map_bases.length > 1
                                            horizontalAlignment: Text.AlignHCenter
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 146
                                            Layout.minimumWidth: 92
                                            spacing: 0

                                            Label {
                                                text: model.playerName || ""
                                                color: model.isHuman ? Design.Theme.focus : Design.Theme.textPrimary
                                                font.pixelSize: Design.Typography.body
                                                font.bold: true
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }

                                            Label {
                                                text: model.isHuman ? qsTr("Slot %1 • click to move seat").arg(Design.Numerals.roman(model.player_id)) : qsTr("Slot %1 • AI").arg(Design.Numerals.roman(model.player_id))
                                                color: Design.Theme.textSecondary
                                                font.pixelSize: Design.Typography.caption
                                                fontSizeMode: Text.HorizontalFit
                                                minimumPixelSize: Design.Typography.minimumSize
                                                wrapMode: Text.WordWrap
                                                maximumLineCount: 2
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true

                                                MouseArea {
                                                    anchors.fill: parent
                                                    enabled: (model.isHuman === true) && map_slots.length > 1
                                                    hoverEnabled: enabled
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: {
                                                        Design.UiSound.toggle();
                                                        cycle_human_slot();
                                                    }
                                                }
                                            }
                                        }

                                        SkirmishChip {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 84
                                            Layout.minimumWidth: 64
                                            caption: qsTr("Colour")
                                            value: model.colorName || qsTr("Colour")
                                            value_color: model.colorHex || Design.Theme.textPrimary
                                            outline: model.colorHex || Design.Theme.borderStrong
                                            interactive: true
                                            tooltip_text: qsTr("Player colour — click to change")
                                            onActivated: cycle_player_color(index)
                                        }

                                        SkirmishChip {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 118
                                            Layout.minimumWidth: 72
                                            caption: qsTr("Base")
                                            value: model.baseName || qsTr("None")
                                            value_color: model.baseName ? Design.Theme.textPrimary : Design.Theme.danger
                                            outline: player_card.focused ? Design.Theme.focus : Design.Theme.borderStrong
                                            interactive: root.map_bases.length > 1
                                            visible: root.map_bases.length > 0
                                            tooltip_text: qsTr("Starting base — click for the next free one, or pick it on the map")
                                            onActivated: {
                                                root.focus_player(index);
                                                cycle_player_base(index);
                                            }
                                        }

                                        SkirmishChip {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 168
                                            Layout.minimumWidth: 100
                                            caption: qsTr("Nation")
                                            value: model.nationName || qsTr("Nation")
                                            emblem_source: root.nation_emblem_for(model.nationId)
                                            interactive: root.city_nation_for(model.player_id) === ""
                                            tooltip_text: interactive ? qsTr("Nation — click to change") : qsTr("This side holds the map's city, so it always plays %1").arg(model.nationName)
                                            onActivated: cycle_player_nation(index)
                                        }

                                        SkirmishChip {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 204
                                            Layout.minimumWidth: 116
                                            caption: qsTr("Commander")
                                            value: model.commanderName || qsTr("Commander")
                                            interactive: true
                                            tooltip_text: model.commanderRole !== "" ? qsTr("%1 — click to change commander").arg(model.commanderRole) : qsTr("Commander — click to change")
                                            onActivated: cycle_player_commander(index)
                                        }

                                        SkirmishChip {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 158
                                            Layout.minimumWidth: 92
                                            visible: !model.isHuman
                                            caption: DifficultyCatalog.label
                                            value: DifficultyCatalog.name_for(model.difficulty)
                                            value_color: DifficultyCatalog.accent_for(model.difficulty)
                                            vector_icon: DifficultyCatalog.icon_for(model.difficulty)
                                            vector_accent: DifficultyCatalog.accent_for(model.difficulty)
                                            interactive: true
                                            tooltip_text: DifficultyCatalog.quip_for(model.difficulty) + "\n" + DifficultyCatalog.summary_for(root.difficulty_presets, model.difficulty) + "\n" + qsTr("Click to change this opponent's difficulty")
                                            onActivated: cycle_player_difficulty(index)
                                        }

                                        SkirmishChip {
                                            Layout.fillWidth: true
                                            Layout.preferredWidth: 86
                                            Layout.minimumWidth: 66
                                            caption: model.teamIcon || Theme.teamIcons[1]
                                            value: qsTr("Team %1").arg(Design.Numerals.roman(model.team_id + 1))
                                            interactive: true
                                            tooltip_text: qsTr("Team — click to change sides")
                                            onActivated: cycle_player_team(index)
                                        }

                                        Design.IronIconButton {
                                            iconText: Design.Icons.close
                                            tooltip: qsTr("Remove this opponent")
                                            visible: !model.isHuman
                                            tone: "destructive"
                                            onClicked: remove_player(index)
                                        }
                                    }

                                    Behavior on opacity  {
                                        NumberAnimation {
                                            duration: Theme.animFast
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                id: dossier

                                Layout.fillWidth: true
                                Layout.preferredHeight: dossier_column.implicitHeight + Theme.spacingMedium * 2
                                radius: Design.Metrics.radiusSmall
                                color: Design.Theme.backgroundRaised
                                border.color: Design.Theme.borderSubtle
                                border.width: 1
                                visible: human_commander_name !== "" && roster_panel.height >= dossier_column.implicitHeight + Theme.spacingMedium * 2 + 68 * 2 + 96

                                ColumnLayout {
                                    id: dossier_column

                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.margins: Theme.spacingMedium
                                    spacing: Theme.spacingTiny

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.spacingSmall

                                        Label {
                                            text: Design.Icons.commander + " " + human_commander_name
                                            color: Design.Theme.focus
                                            font.pixelSize: Design.Typography.body
                                            font.bold: true
                                            font.family: Design.Typography.displayFamily
                                        }

                                        Design.IronBadge {
                                            text: human_nation_name
                                            tone: Design.Theme.textSecondary
                                            visible: human_nation_name !== ""
                                        }

                                        Item {
                                            Layout.fillWidth: true
                                        }
                                    }

                                    Label {
                                        text: human_commander_role
                                        visible: human_commander_role !== ""
                                        color: Design.Theme.textSecondary
                                        font.pixelSize: Design.Typography.caption
                                        font.italic: true
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: human_commander_bonus
                                        visible: human_commander_bonus !== ""
                                        color: Design.Theme.textSecondary
                                        font.pixelSize: Design.Typography.caption
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: human_commander_aura !== "" ? Design.Icons.aura + " " + human_commander_aura : ""
                                        visible: human_commander_aura !== ""
                                        color: Design.Theme.textSecondary
                                        font.pixelSize: Design.Typography.caption
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }

                                    Label {
                                        text: human_commander_rally !== "" ? Design.Icons.rally + " " + human_commander_rally : ""
                                        visible: human_commander_rally !== ""
                                        color: Design.Theme.textSecondary
                                        font.pixelSize: Design.Typography.caption
                                        wrapMode: Text.WordWrap
                                        Layout.fillWidth: true
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Design.Theme.borderSubtle
            }

            ReplayRecordingOptions {
                id: recording_options

                Layout.fillWidth: true
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.spacingMedium

                Row {
                    spacing: Theme.spacingSmall
                    layoutDirection: root.LayoutMirroring.enabled ? Qt.RightToLeft : Qt.LeftToRight

                    Design.IronHotkeyLabel {
                        text: qsTr("↑ ↓ Choose")
                    }

                    Design.IronHotkeyLabel {
                        text: qsTr("Enter Start")
                    }

                    Design.IronHotkeyLabel {
                        text: qsTr("Esc Back")
                    }
                }

                Label {
                    text: validation_error
                    visible: validation_error !== "" && root.has_selection
                    color: Design.Theme.danger
                    font.pixelSize: Design.Typography.label
                    font.bold: true
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }

                Item {
                    Layout.fillWidth: true
                    visible: validation_error === "" || !root.has_selection
                }

                StyledButton {
                    id: observe_button

                    objectName: "observeButton"
                    readonly property bool allowed: root.can_observe()

                    text: qsTr("Observe")
                    button_style: "secondary"
                    implicitWidth: Design.Metrics.space24 * 6
                    implicitHeight: Design.Metrics.controlHeight + Design.Metrics.space8
                    blocked: !allowed
                    disabledReason: qsTr("Pick a battlefield with at least two camps to watch")
                    ToolTip.visible: hovered && allowed
                    ToolTip.text: qsTr("Watch the computer fight itself on this battlefield")
                    ToolTip.delay: Design.Metrics.tooltipDelay
                    onClicked: observe_selection()
                }

                StyledButton {
                    id: play_button

                    readonly property bool allowed: root.has_selection && players_model.count > 0 && validation_error === ""

                    text: qsTr("Play ▶")
                    button_style: "primary"
                    implicitWidth: Design.Metrics.space24 * 8
                    implicitHeight: Design.Metrics.controlHeight + Design.Metrics.space8
                    blocked: !allowed
                    disabledReason: validation_error !== "" ? validation_error : qsTr("Select a battlefield to continue")
                    ToolTip.visible: hovered && allowed
                    ToolTip.text: qsTr("Start the battle (Enter)")
                    ToolTip.delay: Design.Metrics.tooltipDelay
                    onClicked: accept_selection()
                }
            }
        }
    }
}
