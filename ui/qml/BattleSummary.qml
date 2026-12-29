import QtQuick 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

Item {
    id: summaryOverlay

    property var engine: (typeof game !== 'undefined') ? game : null
    property bool is_victory: summaryOverlay.engine !== null && summaryOverlay.engine.victory_state === "victory"
    property bool is_spectator: summaryOverlay.engine !== null && summaryOverlay.engine.victory_state === "spectator"
    property string outcome: summaryOverlay.is_spectator ? "spectator" : (summaryOverlay.is_victory ? "victory" : "defeat")
    property string headline: ""
    property string subtitle: ""
    property string spectatorWinners: ""
    property string factionId: ""
    property string missionName: ""
    property string durationText: ""
    property var armies: []
    property int wildLosses: 0
    readonly property int evacuationBonus: is_mission && !is_spectator && engine.waves ? (engine.waves.evacuation_bonus || 0) : 0
    property bool prepared: false
    property bool preparing: false
    property bool returning_to_menu: false
    property int preparation_generation: 0

    signal closed
    signal return_to_main_menu_requested
    signal retry_requested

    readonly property bool is_mission: summaryOverlay.engine !== null && !!summaryOverlay.engine.setup && summaryOverlay.engine.setup.is_mission_match === true

    function reset_data() {
        summaryOverlay.preparation_generation += 1;
        summaryOverlay.prepared = false;
        summaryOverlay.preparing = false;
        summaryOverlay.returning_to_menu = false;
        menuTransitionTimer.stop();
        summaryOverlay.armies = [];
        summaryOverlay.wildLosses = 0;
        summaryOverlay.durationText = "";
        summaryOverlay.missionName = "";
    }

    function prepare() {
        if (summaryOverlay.prepared || summaryOverlay.preparing)
            return;
        summaryOverlay.preparing = true;
        var generation = summaryOverlay.preparation_generation;
        Qt.callLater(function () {
                if (generation !== summaryOverlay.preparation_generation)
                    return;
                summaryOverlay.build_army_list();
                if (generation !== summaryOverlay.preparation_generation)
                    return;
                summaryOverlay.prepared = true;
                summaryOverlay.preparing = false;
            });
    }

    function show() {
        summaryOverlay.returning_to_menu = false;
        menuTransitionTimer.stop();
        visible = true;
        report.forceActiveFocus();
        summaryOverlay.prepare();
    }

    function hide() {
        summaryOverlay.returning_to_menu = false;
        menuTransitionTimer.stop();
        visible = false;
        summaryOverlay.closed();
    }

    function return_to_main_menu() {
        if (summaryOverlay.returning_to_menu)
            return;
        summaryOverlay.returning_to_menu = true;
        menuTransitionTimer.restart();
    }

    function spectator_winning_team(roster) {
        var best = -1;
        var bestScore = -1;
        for (var i = 0; i < roster.length; ++i) {
            var entry = roster[i];
            var weight = entry.barracks * 1000000 + entry.score;
            if (weight > bestScore) {
                bestScore = weight;
                best = entry.teamId;
            }
        }
        return best;
    }

    function winning_team_id(owners, localTeamId) {
        if (is_victory)
            return localTeamId;
        for (var i = 0; i < owners.length; ++i) {
            if (owners[i].team_id !== localTeamId && (owners[i].type === "Player" || owners[i].type === "AI"))
                return owners[i].team_id;
        }
        return -1;
    }

    function army_name(owner) {
        if (owner.is_contender === false && owner.nation)
            return Design.FactionTheme.nameFor(owner.nation);
        return owner.name;
    }

    function army_key(entry) {
        return entry.teamId + "|" + entry.name.replace(/ \(\d+\)$/, "");
    }

    // Every army is sampled at the same moments, so two halves of one army
    // add up point by point.
    function merge_timelines(a, b) {
        var left = a || [];
        var right = b || [];
        var count = Math.min(left.length, right.length);
        var merged = [];
        for (var i = 0; i < count; ++i) {
            merged.push({
                    "seconds": left[i].seconds,
                    "army": (left[i].army || 0) + (right[i].army || 0),
                    "harvested": (left[i].harvested || 0) + (right[i].harvested || 0),
                    "kills": (left[i].kills || 0) + (right[i].kills || 0),
                    "losses": (left[i].losses || 0) + (right[i].losses || 0)
                });
        }
        return count > 0 ? merged : left.length > 0 ? left : right;
    }

    function merge_duplicate_armies(roster) {
        var merged = [];
        var byKey = {};
        for (var i = 0; i < roster.length; ++i) {
            var entry = roster[i];
            var key = summaryOverlay.army_key(entry);
            var into = entry.isLocal ? undefined : byKey[key];
            if (into === undefined) {
                if (!entry.isLocal)
                    byKey[key] = entry;
                merged.push(entry);
                continue;
            }
            into.name = into.name.replace(/ \(\d+\)$/, "");
            into.kills += entry.kills;
            into.losses += entry.losses;
            into.trained += entry.trained;
            into.barracks += entry.barracks;
            into.score += entry.score;
            into.fieldMarks = (into.fieldMarks || []).concat(entry.fieldMarks || []);
            into.timeline = summaryOverlay.merge_timelines(into.timeline, entry.timeline);
            var classes = Object.assign({}, into.lossesByClass);
            for (var cls in entry.lossesByClass)
                classes[cls] = (Number(classes[cls]) || 0) + (Number(entry.lossesByClass[cls]) || 0);
            into.lossesByClass = classes;
            var kills = Object.assign({}, into.killsByClass);
            for (var kcls in entry.killsByClass)
                kills[kcls] = (Number(kills[kcls]) || 0) + (Number(entry.killsByClass[kcls]) || 0);
            into.killsByClass = kills;
        }
        return merged;
    }

    function build_army_list() {
        if (summaryOverlay.engine === null) {
            summaryOverlay.armies = [];
            return;
        }
        var owners = summaryOverlay.engine.owner_info;
        var localOwnerId = -1;
        var localTeamId = -1;
        for (var i = 0; i < owners.length; ++i) {
            if (owners[i].isLocal) {
                localOwnerId = owners[i].id;
                localTeamId = owners[i].team_id;
                break;
            }
        }
        var winningTeam = winning_team_id(owners, localTeamId);
        var roster = [];
        var longestPlayTime = 0;
        var wildLosses = 0;
        for (var j = 0; j < owners.length; ++j) {
            var owner = owners[j];
            if (owner.type !== "Player" && owner.type !== "AI")
                continue;
            if (owner.is_contender === false)
                continue;
            var stats = summaryOverlay.engine.get_player_stats(owner.id);
            longestPlayTime = Math.max(longestPlayTime, stats.playTimeSec);
            wildLosses += stats.lossesToWild !== undefined ? stats.lossesToWild : 0;
            roster.push({
                    "ownerId": owner.id,
                    "teamId": owner.team_id,
                    "name": summaryOverlay.army_name(owner),
                    "accent": owner.color,
                    "isContender": true,
                    "factionId": owner.nation ? owner.nation : "",
                    "factionName": owner.nation ? Design.FactionTheme.nameFor(owner.nation) : "",
                    "isLocal": !summaryOverlay.is_spectator && owner.id === localOwnerId,
                    "isWinner": owner.team_id === winningTeam,
                    "kills": stats.enemiesKilled,
                    "losses": stats.losses,
                    "trained": stats.troopsRecruited,
                    "barracks": stats.barracksOwned,
                    "timeline": stats.timeline || [],
                    "lossesByClass": stats.lossesByClass || {},
                    "killsByClass": stats.killsByClass || {},
                    "fieldImage": stats.fieldImage || "",
                    "fieldAspect": stats.fieldAspect || 1,
                    "fieldMarks": (stats.fieldMarks || []).map(mark => Object.assign({}, mark, {
                                    "owner": owner.id,
                                    "ink": owner.color
                                })),
                    "allCommanderDamage": stats.allCommanderDamage || 0,
                    "allCommanderStructureDamage": stats.allCommanderStructureDamage || 0,
                    "commanderDamage": stats.commanderDamage || 0,
                    "commanderMenFelled": stats.commanderMenFelled || 0,
                    "commanderStructureDamage": stats.commanderStructureDamage || 0,
                    "score": 0
                });
        }
        roster = summaryOverlay.merge_duplicate_armies(roster);
        for (var m = 0; m < roster.length; ++m) {
            var bonus = roster[m].isLocal ? summaryOverlay.evacuationBonus : 0;
            roster[m].score = roster[m].kills * 100 + roster[m].trained * 10 + roster[m].barracks * 500 + bonus;
        }
        var winnerNames = [];
        if (summaryOverlay.is_spectator) {
            var spectatorWinner = spectator_winning_team(roster);
            for (var k = 0; k < roster.length; ++k) {
                roster[k].isWinner = roster[k].teamId === spectatorWinner;
                if (roster[k].isWinner && roster[k].isContender)
                    winnerNames.push(roster[k].name);
            }
        }
        summaryOverlay.spectatorWinners = winnerNames.join(", ");
        roster.sort(function (a, b) {
                return b.score - a.score;
            });
        summaryOverlay.armies = roster;
        summaryOverlay.wildLosses = wildLosses;
        summaryOverlay.durationText = Design.Numerals.span(longestPlayTime);
        summaryOverlay.missionName = current_mission_name();
    }

    function current_mission_name() {
        var setup = summaryOverlay.engine !== null ? summaryOverlay.engine.setup : null;
        if (!setup || !setup.is_mission_match || !setup.current_mission_objectives)
            return "";
        var objectives = setup.current_mission_objectives();
        return objectives && objectives.title ? objectives.title : "";
    }

    anchors.fill: parent
    visible: false
    z: 101

    Timer {
        id: menuTransitionTimer

        interval: 16
        repeat: false
        onTriggered: {
            if (summaryOverlay.returning_to_menu)
                summaryOverlay.return_to_main_menu_requested();
        }
    }

    Design.BattleReportLayout {
        id: report

        objectName: "battleReport"
        anchors.fill: parent
        enabled: !summaryOverlay.returning_to_menu
        outcome: summaryOverlay.outcome
        factionId: summaryOverlay.factionId
        headline: summaryOverlay.headline
        subtitle: summaryOverlay.is_spectator && summaryOverlay.spectatorWinners !== "" ? qsTr("Held the field: %1").arg(summaryOverlay.spectatorWinners) : summaryOverlay.subtitle
        missionName: summaryOverlay.evacuationBonus > 0 ? qsTr("%1 · Evacuation +%2").arg(summaryOverlay.missionName).arg(summaryOverlay.evacuationBonus) : summaryOverlay.missionName
        durationText: summaryOverlay.durationText
        armies: summaryOverlay.armies
        wildLosses: summaryOverlay.wildLosses
        retryAvailable: !summaryOverlay.is_spectator && !!summaryOverlay.engine && !!summaryOverlay.engine.setup && summaryOverlay.engine.setup.can_restart === true
        retryAction: summaryOverlay.is_mission ? qsTr("Retry mission") : qsTr("Fight it again")
        onDismissed: summaryOverlay.hide()
        onMenuRequested: summaryOverlay.return_to_main_menu()
        onRetryRequested: {
            if (summaryOverlay.returning_to_menu)
                return;
            summaryOverlay.retry_requested();
        }
    }

    Design.IronSlip {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Design.Metrics.space24
        width: preparingLabel.implicitWidth + Design.Metrics.space24 * 2
        height: Design.Metrics.controlHeight
        visible: summaryOverlay.visible && summaryOverlay.preparing && !summaryOverlay.prepared && !summaryOverlay.returning_to_menu
        z: 102

        Text {
            id: preparingLabel

            anchors.centerIn: parent
            text: "…"
            color: Design.Theme.inkMuted
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.label
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: summaryOverlay.visible && summaryOverlay.returning_to_menu
        z: 103
        color: Qt.rgba(Design.Theme.night.r, Design.Theme.night.g, Design.Theme.night.b, 0.72)

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
        }

        Design.IronSlip {
            anchors.centerIn: parent
            width: returningLabel.implicitWidth + Design.Metrics.space24 * 2
            height: Design.Metrics.controlHeight

            Text {
                id: returningLabel

                anchors.centerIn: parent
                text: report.primaryAction + "…"
                color: Design.Theme.ink
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                font.weight: Design.Typography.medium
            }
        }
    }
}
