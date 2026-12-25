import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

// The war painted on a wall, and one painted line at its foot with the orders.
Item {
    id: root

    property var current_campaign: null
    property var campaigns: []
    property int selected_mission_index: -1
    property var campaign_map_state: null
    readonly property int completed_count: {
        if (!current_campaign || !current_campaign.missions)
            return 0;
        var count = 0;
        for (var i = 0; i < current_campaign.missions.length; i++) {
            if (current_campaign.missions[i] && current_campaign.missions[i].completed)
                count++;
        }
        return count;
    }

    property string selected_difficulty: (typeof game !== "undefined" && game.setup) ? game.setup.preferred_difficulty : DifficultyCatalog.defaultId
    property var difficulty_presets: (typeof game !== "undefined" && game.setup) ? game.setup.difficulty_presets : []
    property bool record_replay: false
    property bool record_replay_view: false
    property bool orders_open: false

    readonly property var mission: selected_mission_index >= 0 && current_campaign && current_campaign.missions ? current_campaign.missions[selected_mission_index] : null
    readonly property var definition: mission && mission.mission_id && typeof game !== "undefined" && game.setup.mission_definition ? game.setup.mission_definition(mission.mission_id) : null
    readonly property bool unlocked: !!mission && mission.unlocked !== false

    // One unit is a pixel of a 1920 by 1080 screen; writing never shrinks below reading size.
    readonly property real unit: Math.max(0.76, Math.min(width / 1920, height / 1080)) * Design.A11y.uiScale

    signal mission_selected(string campaign_id, string mission_id, string difficulty)
    signal cancelled

    function refresh_campaigns() {
        if (typeof game !== "undefined" && game.setup.campaigns) {
            campaigns = game.setup.campaigns;
            if (campaigns.length > 0 && !current_campaign)
                current_campaign = campaigns[0];
        }
        build_campaign_state();
        ensure_mission_selection();
    }

    function select_next_unlocked_mission() {
        if (!current_campaign || !current_campaign.missions)
            return;
        var all_completed = current_campaign.missions.length > 0;
        for (var i = 0; i < current_campaign.missions.length; i++) {
            var mission = current_campaign.missions[i];
            if (mission && mission.unlocked && !mission.completed) {
                selected_mission_index = i;
                return;
            }
            if (!mission || !mission.completed)
                all_completed = false;
        }
        if (all_completed) {
            var last_index = current_campaign.missions.length - 1;
            selected_mission_index = last_index;
        }
    }

    function ensure_mission_selection() {
        if (!current_campaign || !current_campaign.missions || current_campaign.missions.length === 0) {
            selected_mission_index = -1;
            return;
        }
        if (selected_mission_index >= 0 && selected_mission_index < current_campaign.missions.length)
            return;
        select_next_unlocked_mission();
    }

    function build_campaign_state() {
        if (!current_campaign || !current_campaign.missions) {
            campaign_map_state = null;
            return;
        }
        var region_stats = {};
        for (var i = 0; i < current_campaign.missions.length; i++) {
            var mission = current_campaign.missions[i];
            if (!mission || !mission.world_region_id)
                continue;
            var region_id = mission.world_region_id;
            if (!region_stats[region_id])
                region_stats[region_id] = {
                    "completed": false,
                    "unlocked": false,
                    "difficulty": ""
                };
            if (mission.completed) {
                region_stats[region_id].completed = true;
                var won_on = mission.completed_difficulty || "";
                if (DifficultyCatalog.rank_for(won_on) > DifficultyCatalog.rank_for(region_stats[region_id].difficulty))
                    region_stats[region_id].difficulty = won_on;
            }
            if (mission.unlocked)
                region_stats[region_id].unlocked = true;
        }
        var provinces = [];
        for (var key in region_stats) {
            if (!region_stats.hasOwnProperty(key))
                continue;
            var state = region_stats[key];
            var owner = state.completed ? "carthage" : (state.unlocked ? "neutral" : "rome");
            provinces.push({
                    "id": key,
                    "owner": owner,
                    "difficulty": state.difficulty
                });
        }
        campaign_map_state = {
            "provinces": provinces
        };
    }

    onVisibleChanged: {
        if (visible && typeof game !== "undefined" && game.setup.load_campaigns)
            campaign_refresh_timer.restart();
        else
            campaign_refresh_timer.stop();
    }

    Timer {
        id: campaign_refresh_timer

        interval: 30
        repeat: false
        onTriggered: {
            if (!root.visible || typeof game === "undefined" || !game.setup.load_campaigns)
                return;
            game.setup.load_campaigns();
            root.refresh_campaigns();
        }
    }
    onCurrent_campaignChanged: {
        build_campaign_state();
        ensure_mission_selection();
    }
    // The dispatch opens with its date, which is written beside the title already.
    function first_sentence(text) {
        var plain = String(text || "").replace(/^[^:]{0,40}\d[^:]{0,40}:\s*/, "");
        var end = plain.search(/[.!?](\s|$)/);
        plain = end < 0 ? plain : plain.slice(0, end + 1);
        return plain.charAt(0).toUpperCase() + plain.slice(1);
    }

    function start() {
        if (root.unlocked && current_campaign)
            root.mission_selected(current_campaign.id, mission.mission_id, root.selected_difficulty);
    }

    function choose_difficulty(place) {
        if (place >= 0 && place < DifficultyCatalog.entries.length)
            root.selected_difficulty = DifficultyCatalog.entries[place].id;
    }

    function leave() {
        if (root.orders_open)
            root.orders_open = false;
        else
            root.cancelled();
    }

    anchors.fill: parent
    focus: true
    Keys.forwardTo: [campaign_map_panel.key_handler]
    Keys.onPressed: function (event) {
        event.accepted = true;
        switch (event.key) {
        case Qt.Key_Escape:
            root.leave();
            break;
        case Qt.Key_Return:
        case Qt.Key_Enter:
            root.start();
            break;
        case Qt.Key_O:
            root.orders_open = !root.orders_open;
            break;
        case Qt.Key_R:
            root.record_replay = !root.record_replay;
            break;
        case Qt.Key_V:
            root.record_replay_view = root.record_replay && !root.record_replay_view;
            break;
        case Qt.Key_1:
        case Qt.Key_2:
        case Qt.Key_3:
        case Qt.Key_4:
            root.choose_difficulty(event.key - Qt.Key_1);
            break;
        default:
            event.accepted = false;
        }
    }
    onRecord_replayChanged: {
        if (!record_replay)
            record_replay_view = false;
    }

    Connections {
        function onCampaigns_changed() {
            refresh_campaigns();
        }

        target: (typeof game !== "undefined") ? game.setup : null
    }

    component Lettering: Text {
        color: "#f6ecd6"
        font.family: Design.Typography.family
        font.bold: true
        font.pixelSize: Design.Typography.painted(23, root.unit)
        y: 22.5 * root.unit - baselineOffset
    }

    // A stretch of the painted line with something written on it.
    component Stretch: Item {
        id: stretch

        property real before: 36 * root.unit
        property real after: 40 * root.unit
        default property alias words: row.data
        property alias spacing: row.spacing
        readonly property alias words_width: row.width

        width: row.width + before + after
        height: 30 * root.unit

        BrushLine {
            unit: root.unit
            width: parent.width
            height: 36 * root.unit
            anchors.bottom: parent.bottom
        }

        MouseArea {
            anchors.fill: parent
        }

        Row {
            id: row

            x: stretch.before
            spacing: 24 * root.unit
        }
    }

    MediterraneanMapPanel {
        id: campaign_map_panel

        objectName: "campaignMapPanel"
        anchors.fill: parent
        foot: 30 * root.unit
        name_size: Math.round(22 * root.unit)
        title_size: Math.round(40 * root.unit)
        selected_mission: root.mission
        missions: current_campaign ? current_campaign.missions : []
        reached_mission: root.completed_count
        campaign_state: root.campaign_map_state
        onMission_chosen: function (order) {
            root.selected_mission_index = order;
        }
    }

    CampaignOrders {
        objectName: "campaignOrders"
        anchors.bottom: title_line.top
        x: 12 * root.unit
        visible: root.orders_open && root.mission !== null
        mission: root.mission
        definition: root.definition
        unit: root.unit
        room: root.height - 110 * root.unit
    }

    // Which battle, on a short stroke; what the dispatch says of it, on the line.
    Stretch {
        id: title_line

        visible: root.mission !== null
        x: -30 * root.unit
        before: 56 * root.unit
        anchors.bottom: dispatch_line.top
        anchors.bottomMargin: 3 * root.unit

        Lettering {
            objectName: "campaignMissionTitle"
            text: root.definition && root.definition.title ? root.definition.title : ""
            font.pixelSize: Design.Typography.painted(28, root.unit)
        }

        Lettering {
            text: {
                var words = root.mission ? campaign_map_panel.battle_words[root.mission.mission_id] : null;
                var date = words ? words[1] : "";
                return root.mission && root.mission.completed && root.mission.completed_difficulty ? qsTr("%1, won on %2").arg(date).arg(DifficultyCatalog.name_for(root.mission.completed_difficulty)) : date;
            }
        }
    }

    Stretch {
        id: dispatch_line

        // Too long to stand beside the deeds: a line of its own above them.
        readonly property bool alone: dispatch.implicitWidth > deeds_line.x - 100 * root.unit

        objectName: "campaignDispatch"
        visible: root.mission !== null
        x: -30 * root.unit
        before: 56 * root.unit
        anchors.bottom: !alone ? parent.bottom : difficulty_line.beside ? deeds_line.top : difficulty_line.top
        anchors.bottomMargin: alone ? 3 * root.unit : 0

        Lettering {
            id: dispatch

            width: Math.min(implicitWidth, (dispatch_line.alone ? root.width : deeds_line.x) - 100 * root.unit)
            text: root.mission ? root.first_sentence(root.mission.intro_text) : ""
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: 13
            elide: Text.ElideRight
        }
    }

    Stretch {
        id: difficulty_line

        // Beside the deeds when there is room, else on a stroke of its own.
        readonly property bool first: dispatch_line.alone && beside
        readonly property real gap_from: dispatch_line.alone ? 0 : dispatch.implicitWidth + 66 * root.unit
        readonly property bool beside: gap_from + words_width + 96 * root.unit < deeds_line.x

        objectName: "campaignDifficultySelector"
        visible: root.mission !== null
        x: first ? -30 * root.unit : beside ? Math.round((gap_from + deeds_line.x - width) / 2) : root.width - width + 30 * root.unit
        before: (first ? 56 : 40) * root.unit
        after: beside ? 40 * root.unit : 56 * root.unit
        anchors.bottom: beside ? parent.bottom : deeds_line.top
        anchors.bottomMargin: beside ? 0 : 3 * root.unit

        Repeater {
            id: difficulty_words

            model: DifficultyCatalog.entries

            delegate: BrushWord {
                required property var modelData

                objectName: "difficultyWord_" + modelData.id
                text: modelData.name
                unit: root.unit
                in_force: root.selected_difficulty === modelData.id
                about: DifficultyCatalog.summary_for(root.difficulty_presets, modelData.id)
                onChosen: root.selected_difficulty = modelData.id
                onLitChanged: difficulty_said.about = lit ? modelData.id : (difficulty_said.about === modelData.id ? "" : difficulty_said.about)
            }
        }
    }

    // What the difficulty under the pointer changes.
    Stretch {
        id: difficulty_said

        property string about: ""

        visible: about.length > 0
        x: Math.round(Math.min(root.width - width, difficulty_line.x + (difficulty_line.width - width) / 2))
        anchors.bottom: dispatch_line.alone ? title_line.top : difficulty_line.top
        anchors.bottomMargin: 3 * root.unit

        Lettering {
            text: DifficultyCatalog.summary_for(root.difficulty_presets, difficulty_said.about).split(" \u00b7 ").join(", ")
        }
    }

    Stretch {
        id: deeds_line

        x: root.width - width + 30 * root.unit
        after: 56 * root.unit
        anchors.bottom: parent.bottom

        BrushWord {
            objectName: "campaignOrdersWord"
            key: "O"
            text: qsTr("Orders")
            unit: root.unit
            in_force: root.orders_open
            onChosen: root.orders_open = !root.orders_open
        }

        BrushWord {
            objectName: "recordMatchWord"
            key: "R"
            text: qsTr("Record")
            about: qsTr("Keep this match\u2019s command log on this device.")
            unit: root.unit
            in_force: root.record_replay
            onChosen: root.record_replay = !root.record_replay
        }

        BrushWord {
            objectName: "campaignStartWord"
            key: qsTr("Enter")
            text: root.mission && root.mission.completed ? qsTr("Fight again") : qsTr("Start")
            unit: root.unit
            painted: root.unlocked
            main: true
            about: root.unlocked ? "" : qsTr("Win the battles before this one first.")
            onChosen: root.start()
        }

        BrushWord {
            objectName: "campaignBackWord"
            key: "Esc"
            text: qsTr("Back")
            unit: root.unit
            onChosen: root.leave()
        }
    }

    Stretch {
        id: record_line

        visible: root.record_replay
        x: root.width - width + 30 * root.unit
        after: 56 * root.unit
        anchors.bottom: difficulty_line.beside ? deeds_line.top : difficulty_line.top
        anchors.bottomMargin: 3 * root.unit

        BrushWord {
            key: "V"
            text: qsTr("With camera and selection")
            about: qsTr("Save the camera, selections and pointer in a separate file beside the match.")
            unit: root.unit
            in_force: root.record_replay_view
            onChosen: root.record_replay_view = !root.record_replay_view
        }
    }
}
