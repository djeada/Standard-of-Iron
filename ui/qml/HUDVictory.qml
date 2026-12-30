import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

Design.IronOutcomeOverlay {
    id: victoryOverlay

    signal return_to_main_menu_requested
    signal campaign_requested
    signal retry_requested
    signal checkpoint_requested(string slot_name)

    property int strip_top_margin: Design.Metrics.space24 * 3

    readonly property string checkpoint: victoryOverlay.victoryState === "defeat" && victoryOverlay.game_ready() && game.saves ? (game.saves.checkpoint_slot || "") : ""
    readonly property bool can_retry: victoryOverlay.game_ready() && !!game.setup && game.setup.can_restart === true && game.victory_state !== "spectator"

    function game_ready() {
        return typeof game !== 'undefined' && game !== null;
    }

    function victory_state() {
        return game_ready() ? game.victory_state : "";
    }

    function reset_state() {
        victoryOverlay.reset();
    }

    function force_hide() {
        victoryOverlay.forceHide();
    }

    property bool storyHeld: false
    held: storyHeld || performanceActive
    readonly property bool performanceActive: victoryOverlay.game_ready() && ((game.commander_message && game.commander_message.holds_outcome) || (game.commander && game.commander.finale !== undefined && game.commander.finale !== ""))
    victoryState: victoryOverlay.victory_state()
    victoryHeadline: {
        if (!victoryOverlay.game_ready() || !game.mission)
            return "";
        var convoy = game.mission.convoy;
        if (convoy && convoy.wagons && convoy.wagons.length)
            return qsTr("The road is open");
        var watch = game.mission.watch;
        if (watch && watch.sites && watch.sites.length)
            return qsTr("The roll call ends");
        return "";
    }
    outcomeReason: {
        if (!victoryOverlay.game_ready())
            return "";
        var bridge = game.waves && game.waves.bridge;
        if (bridge && bridge.bridge) {
            if (victoryOverlay.victory_state() === "victory")
                return qsTr("Endless survival unlocked. Choose Start endless during preparation on your next visit.");
            if (bridge.endless)
                return qsTr("Endless survival · %1 waves held").arg(bridge.cleared) + " · " + (bridge.cleared > bridge.best_run ? qsTr("Your longest stand yet") : qsTr("Longest stand: %1").arg(bridge.best_run)) + "\n" + game.outcome_reason;
        }
        var convoy = game.mission ? game.mission.convoy : null;
        if (victoryOverlay.victory_state() === "victory" && convoy && convoy.wagons) {
            var loads = [];
            for (var i = 0; i < convoy.wagons.length; ++i) {
                if (convoy.wagons[i].state === "safe")
                    loads.push(convoy.wagons[i].name);
            }
            return qsTr("%1 of %2 wagons reached the outpost.").arg(convoy.delivered).arg(convoy.wagons.length) + " " + (convoy.report || loads.join("  ·  "));
        }
        var watch = game.mission ? game.mission.watch : null;
        if (victoryOverlay.victory_state() === "victory" && watch && watch.sites) {
            var silenced = 0;
            for (var j = 0; j < watch.sites.length; ++j) {
                if (watch.sites[j].optional && watch.sites[j].complete)
                    silenced++;
            }
            return qsTr("Posts rescued · %1    Side shrines purified · %2").arg(watch.rescued).arg(silenced);
        }
        return game.outcome_reason;
    }
    isTutorial: victoryOverlay.game_ready() && !!game.tutorial && game.tutorial.finished
    isCampaignMission: victoryOverlay.game_ready() && game.setup.is_mission_match
    campaignCompleted: victoryOverlay.game_ready() && game.setup.campaign_completed === true
    factionId: victoryOverlay.game_ready() ? game.local_player_nation : ""
    retryAction: victoryOverlay.can_retry ? (victoryOverlay.isCampaignMission ? qsTr("Retry mission") : qsTr("Fight it again")) : ""
    secondaryAction: victoryOverlay.checkpoint !== "" ? qsTr("Resume at Barrow Field") : victoryOverlay.outcomeKind === "training" ? qsTr("March the Campaign") : victoryOverlay.can_retry && game.setup.can_swap_bases === true ? qsTr("Swap camps") : ""
    menuAction: qsTr("Return to Menu")
    stripTopMargin: victoryOverlay.strip_top_margin

    onReportRequested: battleSummary.show()
    onSecondaryRequested: {
        if (victoryOverlay.checkpoint !== "") {
            var slot = victoryOverlay.checkpoint;
            victoryOverlay.reset();
            victoryOverlay.checkpoint_requested(slot);
            return;
        }
        if (victoryOverlay.outcomeKind !== "training") {
            if (game.setup.prepare_swapped_rematch()) {
                victoryOverlay.reset();
                victoryOverlay.retry_requested();
            }
            return;
        }
        victoryOverlay.reset();
        victoryOverlay.campaign_requested();
    }
    onRetryRequested: {
        victoryOverlay.reset();
        victoryOverlay.retry_requested();
    }
    onMenuRequested: {
        victoryOverlay.reset();
        victoryOverlay.return_to_main_menu_requested();
    }

    Connections {
        function onVictory_state_changed() {
            victoryOverlay.onOutcomeChanged();
            battleSummary.reset_data();
            if (victoryOverlay.victory_state() !== "")
                battleSummary.prepare();
        }

        target: victoryOverlay.game_ready() ? game : null
    }

    BattleSummary {
        id: battleSummary

        anchors.fill: parent
        outcome: victoryOverlay.outcomeKind
        factionId: victoryOverlay.factionId
        headline: victoryOverlay.headline
        subtitle: victoryOverlay.subtitle
        onClosed: {
            victoryOverlay.showingSummary = false;
        }
        onReturn_to_main_menu_requested: {
            victoryOverlay.reset();
            victoryOverlay.return_to_main_menu_requested();
        }

        Connections {
            function onRetry_requested() {
                victoryOverlay.reset();
                victoryOverlay.retry_requested();
            }

            ignoreUnknownSignals: true
            target: (typeof battleSummary.retry_requested === 'function') ? battleSummary : null
        }
    }
}
