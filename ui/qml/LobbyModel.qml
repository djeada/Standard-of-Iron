import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The session is authoritative. The only local choice in the lobby is the
// side whose next base the host is placing.
QtObject {
    id: lobby

    required property var session
    required property var setup
    property int focused_owner: 0

    readonly property var info: session ? session.state : ({})
    readonly property string phase: info.phase || "idle"
    readonly property bool hosting: info.role === "host"
    readonly property var seats: Array.from(info.seats || [])
    readonly property var maps: Array.from(setup && setup.maps || [])
    readonly property var nations: Array.from(setup && setup.nations || [])
    readonly property var local_seat: seats.find(seat => seat.local) || null
    readonly property var open_seats: seats.filter(seat => seat.kind !== "closed")
    readonly property var players: open_seats.filter(seat => seat.kind === "human" && seat.name)
    readonly property int ready_human_count: players.filter(seat => seat.ready).length
    readonly property int filled_seat_count: players.length + open_seats.filter(seat => seat.kind === "computer").length
    readonly property bool ready: !!local_seat && local_seat.ready === true
    readonly property bool can_start: info.can_start === true
    readonly property var taken_colors: open_seats.map(seat => seat.color)
    readonly property var focused_seat: hosting ? open_seats.find(seat => seat.owner === focused_owner) || local_seat : local_seat

    readonly property int map_index: maps.findIndex(entry => file_name(entry.path) === file_name(info.map))
    readonly property var lobby_map_entry: maps[map_index] || null
    readonly property string map_name: lobby_map_entry ? lobby_map_entry.name : file_name(info.map)
    readonly property string lobby_map_path: lobby_map_entry ? lobby_map_entry.path || "" : ""
    readonly property var map_bases: lobby_map_path && setup && setup.map_bases ? Array.from(setup.map_bases(lobby_map_path) || []) : []
    readonly property int starting_gold: info.starting_gold !== undefined ? info.starting_gold : -1

    readonly property var commander_lists: {
        var result = {};
        for (var i = 0; i < nations.length; ++i) {
            if (setup && setup.commanders_for_nation)
                result[nations[i].id] = setup.commanders_for_nation(nations[i].id);
        }
        return result;
    }

    // Preserve identity across unrelated state updates. Only a change of side,
    // colour or camp should invalidate MapPreview's rendered battlefield.
    readonly property string preview_key: JSON.stringify(open_seats.map(seat => ({
                        "player_id": seat.owner,
                        "colorHex": seat.color_hex,
                        "baseKey": seat.base || ""
                    })))
    readonly property var preview_configs: JSON.parse(preview_key)
    readonly property var base_owners: {
        const owners = {};
        for (const seat of open_seats) {
            if (seat.base)
                owners[seat.base] = seat_summary(seat);
        }
        return owners;
    }

    function file_name(path) {
        return String(path || "").split("/").pop();
    }

    function seat_summary(seat) {
        const nation = nations.find(candidate => candidate.id === seat.nation);
        return {
            "colorHex": seat.color_hex,
            "owner": seat.name || (seat.kind === "computer" ? qsTranslate("MultiplayerPanel", "Computer Commander") : qsTranslate("MultiplayerPanel", "Open Seat")),
            "nationId": seat.nation || "",
            "nationName": nation ? nation.name : Design.FactionTheme.describe(seat.nation || "").name
        };
    }

    function base_name(key) {
        const base = key && map_bases.find(candidate => String(candidate.key) === key);
        return base ? String(base.name) : "";
    }

    function claim_base(key) {
        if (session && focused_seat)
            session.set_seat_base(focused_seat.owner, key);
    }
}
