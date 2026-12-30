import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

// The war painted on a wall, with the road and its orders down the western edge.
Item {
    id: root

    property var current_campaign: null
    property var campaigns: []
    property int selected_mission_index: -1
    property var campaign_map_state: null
    readonly property var missions: current_campaign && current_campaign.missions ? current_campaign.missions : []
    readonly property int completed_count: missions.filter(entry => entry && entry.completed).length
    readonly property bool finished: missions.length > 0 && completed_count === missions.length
    // The standard stays with the army when the player looks ahead or revisits a battle.
    readonly property int current_index: missions.findIndex(entry => entry && entry.unlocked !== false && !entry.completed)
    readonly property int initial_index: current_index >= 0 ? current_index : finished ? missions.length - 1 : missions.length ? 0 : -1

    property string selected_difficulty: (typeof game !== "undefined" && game.setup) ? game.setup.preferred_difficulty : DifficultyCatalog.defaultId
    property var difficulty_presets: (typeof game !== "undefined" && game.setup) ? game.setup.difficulty_presets : []
    property bool record_replay: false
    property bool record_replay_view: false
    property bool orders_open: false

    readonly property var mission: missions[selected_mission_index] || null
    readonly property var definition: mission && mission.mission_id && typeof game !== "undefined" && game.setup.mission_definition ? game.setup.mission_definition(mission.mission_id) : null
    readonly property bool unlocked: !!mission && mission.unlocked !== false
    readonly property var battle_words: campaign_map_panel.battle_words
    readonly property string mission_title: (definition && definition.title) || (mission && mission.title) || place_name(selected_mission_index)
    readonly property string description: (definition && definition.summary) || (mission && (mission.summary || mission.intro_text)) || ""
    readonly property real foot: height - Math.min(difficulty_line.y, map_tools.y, record_replay ? record_line.y : deeds_line.y) + 6 * unit

    // One unit is a pixel of a 1920 by 1080 screen; writing never shrinks below reading size.
    readonly property real unit: Math.max(0.76, Math.min(width / 1920, height / 1080)) * Design.A11y.uiScale

    signal mission_selected(string campaign_id, string mission_id, string difficulty)
    signal cancelled

    function place_name(index) {
        var entry = missions[index];
        if (!entry)
            return "";
        var words = battle_words && battle_words[entry.mission_id];
        return words ? words[0] : entry.title || Design.Icons.humanise(entry.mission_id);
    }

    function status_for(index) {
        var entry = missions[index];
        if (!entry)
            return "";
        if (entry.completed)
            return qsTr("Won");
        if (index === current_index)
            return qsTr("Current");
        if (entry.unlocked !== false)
            return qsTr("Available");
        return current_index >= 0 && index === current_index + 1 ? qsTr("Next") : qsTr("Locked");
    }

    function refresh_campaigns() {
        if (typeof game === "undefined" || !game.setup.campaigns)
            return;
        // A reload replaces the catalog, including the progress on every mission.
        var id = current_campaign && current_campaign.id;
        campaigns = game.setup.campaigns;
        current_campaign = campaigns.find(entry => entry.id === id) || campaigns[0] || null;
    }

    function choose_mission(index) {
        if (missions[index]) {
            selected_mission_index = index;
            campaign_map_panel.reveal(index);
        }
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
        else {
            campaign_refresh_timer.stop();
            orders_open = false;
        }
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
            root.selected_mission_index = root.initial_index;
            campaign_map_panel.reset_view();
        }
    }
    onCurrent_campaignChanged: build_campaign_state()
    onInitial_indexChanged: selected_mission_index = initial_index
    onMissionsChanged: {
        if (!missions[selected_mission_index])
            selected_mission_index = initial_index;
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
        foot: root.foot
        inset: root.mission ? road.width : 0
        name_size: Design.Typography.painted(22, root.unit)
        title_size: Design.Typography.painted(34, root.unit)
        selected_mission: root.mission
        missions: root.missions
        reached_mission: root.finished ? root.missions.length : Math.max(0, root.current_index)
        current_index: root.current_index
        campaign_state: root.campaign_map_state
        onMission_chosen: function (order) {
            root.choose_mission(order);
        }
    }

    Item {
        visible: root.mission !== null
        anchors.fill: road

        BorderImage {
            anchors.fill: parent
            anchors.leftMargin: -16 * root.unit
            anchors.topMargin: -16 * root.unit
            anchors.bottomMargin: -6 * root.unit
            source: "qrc:/assets/ui/wall_piece.png"
            border.left: 12
            border.right: 12
            border.top: 12
            border.bottom: 2
        }

        MouseArea {
            anchors.fill: parent
            onWheel: function (wheel) {
                wheel.accepted = true;
            }
        }
    }

    CampaignRoad {
        id: road

        visible: root.mission !== null && !root.orders_open
        width: Math.min(484 * root.unit, parent.width * 0.39)
        height: difficulty_line.y - 6 * root.unit
        unit: root.unit
        campaign_title: root.current_campaign ? root.current_campaign.title || "" : ""
        progress: root.finished ? qsTr("Campaign complete") : qsTr("%1 of %2 won").arg(root.completed_count).arg(root.missions.length)
        places: root.missions.map((entry, index) => root.place_name(index))
        statuses: root.missions.map((entry, index) => root.status_for(index))
        current_index: root.current_index
        selected_index: root.selected_mission_index
        title: root.mission_title
        description: root.description
        date: {
            var words = root.mission ? root.battle_words[root.mission.mission_id] : null;
            return words ? words[1] : "";
        }
        note: {
            if (!root.mission)
                return "";
            if (!root.unlocked)
                return root.selected_mission_index > 0 ? qsTr("Locked until you win %1.").arg(root.place_name(root.selected_mission_index - 1)) : qsTr("Locked");
            if (root.mission.completed && root.mission.completed_difficulty)
                return qsTr("Won on %1").arg(DifficultyCatalog.name_for(root.mission.completed_difficulty));
            return "";
        }
        onChosen: function (index) {
            root.choose_mission(index);
        }
    }

    CampaignOrders {
        id: orders

        objectName: "campaignOrders"
        anchors.bottom: road.bottom
        visible: root.orders_open && root.mission !== null
        mission: root.mission
        definition: root.definition
        title: root.mission_title
        unit: root.unit
        width: road.width
        height: road.height
    }

    Stretch {
        id: map_tools

        readonly property bool beside: width + difficulty_line.width + deeds_line.width < root.width + 60 * root.unit

        x: beside ? (difficulty_line.width + root.width - deeds_line.width - width) / 2 : root.width - width + 30 * root.unit
        anchors.bottom: beside ? parent.bottom : deeds_line.top
        anchors.bottomMargin: beside ? 0 : 6 * root.unit
        visible: root.mission !== null

        BrushWord {
            text: "−"
            unit: root.unit
            about: qsTr("Zoom out")
            onChosen: campaign_map_panel.zoom_center(1.1)
        }
        BrushWord {
            text: "+"
            unit: root.unit
            about: qsTr("Zoom in")
            onChosen: campaign_map_panel.zoom_center(0.9)
        }
        BrushWord {
            objectName: "campaignOverviewWord"
            text: qsTr("Overview")
            key: qsTr("Home")
            unit: root.unit
            about: qsTr("Show the whole route")
            onChosen: campaign_map_panel.reset_view()
        }
    }

    Stretch {
        id: difficulty_line

        readonly property bool beside: width + deeds_line.width < root.width + 60 * root.unit

        objectName: "campaignDifficultySelector"
        visible: root.mission !== null
        x: -30 * root.unit
        before: 56 * root.unit
        anchors.bottom: beside ? parent.bottom : width + map_tools.width < root.width + 60 * root.unit ? deeds_line.top : map_tools.top
        anchors.bottomMargin: beside ? 0 : 6 * root.unit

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
        x: -30 * root.unit
        before: 56 * root.unit
        anchors.bottom: difficulty_line.top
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
            text: root.orders_open ? qsTr("Close orders") : qsTr("Orders")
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
            text: !root.unlocked ? qsTr("Locked") : root.mission.completed ? qsTr("Fight again") : qsTr("Start")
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
        anchors.bottom: map_tools.beside ? deeds_line.top : map_tools.top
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
