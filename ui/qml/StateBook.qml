import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

// What the screen tells the player about the match as a whole: the task, the stores, the
// men, the builders without work. It draws nothing.
Item {
    id: book

    function game_ready() {
        return typeof game !== 'undefined' && game !== null;
    }

    readonly property bool missionStaged: game_ready() && game.mission && game.mission.staged

    readonly property var convoyStatus: game_ready() && game.mission && game.mission.convoy ? game.mission.convoy : ({})

    readonly property bool convoyEscort: (convoyStatus.wagons || []).length > 0

    readonly property bool objectivesAvailable: game_ready() && !game.is_spectator_mode && (book.missionStaged || (!!game.setup && game.setup.is_mission_match === true))

    readonly property string primaryObjectiveText: {
        if (!missionStaged)
            return "";
        if (game.mission.active_index < 0)
            return qsTr("All objectives complete");
        // The task alone, without its full stop: a count may follow, and the rest is in the tooltip.
        var staged = game.mission.active_title.split(/[.。](?:\s|$)/)[0];
        if (game.mission.active_detail !== "")
            return staged;
        if (game.mission.active_required > 1)
            staged += qsTr(" (%1/%2)").arg(game.mission.active_progress).arg(game.mission.active_required);
        return staged;
    }

    readonly property string objectiveDetailText: (book.missionStaged && game.mission.active_detail) ? game.mission.active_detail : ""

    readonly property string objectiveCompactText: (book.missionStaged && game.mission.active_compact_detail) ? game.mission.active_compact_detail : ""

    readonly property string objectivePercentText: book.objectiveDetailText !== "" ? qsTr("%1%").arg(Math.floor(game.mission.active_fraction * 100)) : ""

    function objective_tooltip(canFocusTarget) {
        var lines = [];
        if (book.missionStaged && game.mission.active_index >= 0)
            lines.push(game.mission.active_title);
        else if (book.primaryObjectiveText !== "")
            lines.push(book.primaryObjectiveText);
        if (book.objectiveDetailText !== "")
            lines.push(book.objectiveDetailText);
        if (book.missionStaged && game.mission.active_hint !== "" && lines.indexOf(game.mission.active_hint) < 0)
            lines.push(game.mission.active_hint);
        if (canFocusTarget)
            lines.push(qsTr("Click to look at the objective."));
        return lines.join("\n");
    }

    // --- What time it is: the end of the mission, and the next wave

    function countdown(seconds) {
        const whole = Math.max(0, Math.ceil(seconds));
        return Math.floor(whole / 60) + ":" + String(whole % 60).padStart(2, "0");
    }

    readonly property real seconds_left: game_ready() && game.mission ? game.mission.seconds_until_deadline : -1
    readonly property bool timed: seconds_left >= 0

    readonly property var waves: game_ready() && game.waves && game.waves.active && game.waves.total_phases > 0 && !book.convoyEscort && !(game.tutorial && game.tutorial.holds_mission_clock) ? game.waves : null
    readonly property bool wave_near: waves !== null && (waves.state === "incoming" || waves.state === "engaged")
    readonly property string wave_words: !waves ? "" : waves.state === "complete" ? qsTr("Broken") : waves.state === "engaged" ? qsTr("%1 left").arg(waves.live_enemies) : waves.seconds_until_next >= 0 ? countdown(waves.seconds_until_next) : qsTr("Incoming")
    readonly property string wave_number: !waves ? "" : qsTr("wave %1 of %2").arg(Math.max(1, waves.current_phase)).arg(waves.total_phases)

    readonly property var economy: game_ready() && game.economy ? game.economy : null

    function resource_amount(kind) {
        if (!game_ready() || !game.selected_player_state || !game.selected_player_state.resources)
            return 0;
        return game.selected_player_state.resources[kind] || 0;
    }

    readonly property var resource_entries: {
        var entries = economy && economy.resources ? economy.resources : [];
        var shown = [];
        for (var i = 0; i < entries.length; ++i) {
            if (entries[i].relevant !== false)
                shown.push(entries[i]);
        }
        if (shown.length > 0)
            return shown;
        var fallback = [];
        for (var k = 0; k < EconomyGuide.resourceOrder.length; ++k) {
            var key = EconomyGuide.resourceOrder[k];
            fallback.push({
                    "key": key,
                    "amount": resource_amount(key)
                });
        }
        return fallback;
    }

    function resource_entry(key) {
        for (var i = 0; i < book.resource_entries.length; ++i) {
            if (book.resource_entries[i].key === key)
                return book.resource_entries[i];
        }
        return null;
    }

    function resource_status(entry) {
        if (!entry || !entry.shortfall || entry.shortfall <= 0)
            return "default";
        return "warning";
    }

    function select_idle_builders() {
        if (!game_ready() || !game.orders || !game.orders.select_idle_builders)
            return;
        // First click selects them; a second click while they are still the
        // selection brings the camera to them.
        if (book.idle_selection_pending_focus && game.has_units_selected && game.camera && game.camera.center_on_selection) {
            game.camera.center_on_selection();
            book.idle_selection_pending_focus = false;
            return;
        }
        if (game.orders.select_idle_builders() > 0) {
            book.idle_selection_pending_focus = true;
            idleFocusReset.restart();
        } else {
            Design.Notifications.ambient(qsTr("No idle builders"));
        }
    }

    property bool idle_selection_pending_focus: false

    function cycle_production_building(focus_camera) {
        if (!game_ready() || !game.orders || !game.orders.cycle_production_building)
            return;
        if (game.orders.cycle_production_building("") > 0) {
            if (focus_camera && game.camera && game.camera.center_on_selection)
                game.camera.center_on_selection();
        } else {
            Design.Notifications.ambient(qsTr("No production buildings available"));
        }
    }

    function manpower() {
        return game_ready() && game.selected_player_state ? (game.selected_player_state.manpower || 0) : 0;
    }

    function manpower_tooltip() {
        var state = game_ready() ? game.selected_player_state : null;
        if (state && state.manpower_tooltip)
            return state.manpower_tooltip;
        return qsTr("Men in the field: %1 of %2.\nEvery recruit costs the men in its squad; reserve held at a barracks raises the cap.").arg(book.manpower()).arg(book.manpower_cap());
    }

    function manpower_cap() {
        return game_ready() && game.selected_player_state ? (game.selected_player_state.manpower_cap || 0) : 0;
    }

    function manpower_status() {
        var cap = manpower_cap();
        if (cap <= 0)
            return "disabled";
        var count = manpower();
        if (count >= cap)
            return "danger";
        if (count >= cap * 0.8)
            return "warning";
        return "default";
    }

    function owner_count(type) {
        var owners = game_ready() ? (game.owner_info || []) : [];
        var count = 0;
        for (var i = 0; i < owners.length; ++i) {
            if (owners[i].type === type && owners[i].is_contender !== false)
                count++;
        }
        return count;
    }

    function owners_tooltip() {
        var owners = game_ready() ? (game.owner_info || []) : [];
        var lines = [];
        for (var i = 0; i < owners.length; ++i) {
            if (owners[i].is_contender === false || (owners[i].type !== "Player" && owners[i].type !== "AI"))
                continue;
            var line = owners[i].name;
            if (owners[i].isLocal)
                line += qsTr(" [You]");
            lines.push(line);
        }
        return lines.join("\n");
    }

    Timer {
        id: idleFocusReset

        interval: 4000
        onTriggered: book.idle_selection_pending_focus = false
    }

    readonly property int idle_builders: economy && economy.help && economy.help.idle_builder_count !== undefined ? economy.help.idle_builder_count : 0

    // Where the tasks of the mission lie on the map.
    readonly property var task_pins: {
        if (!game_ready() || !game.mission)
            return [];
        if (convoyStatus.pins)
            return convoyStatus.pins;
        const watch = game.mission.watch;
        return watch && watch.pins ? watch.pins : game.mission.markers;
    }
}
