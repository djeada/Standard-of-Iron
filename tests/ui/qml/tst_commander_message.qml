import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Design 1.0
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "CommanderMessagePanel"
    when: windowShown
    width: 640
    height: 360
    visible: true

    function makeSource(text) {
        return sourceComponent.createObject(testCase, {
                "text": text
            });
    }

    function makePanel(source) {
        var panel = panelComponent.createObject(testCase, {
                "source": source
            });
        verify(panel !== null, "the commander message panel was not created");
        wait(1);
        return panel;
    }

    function test_the_panel_loads_without_a_dangling_signal_handler() {
        failOnWarning(/no signal of the target matches the name/);
        var source = testCase.makeSource("Hold the line.");
        var panel = testCase.makePanel(source);
        wait(1);
        panel.destroy();
        source.destroy();
    }

    function test_a_new_message_rewinds_the_typewriter() {
        var source = testCase.makeSource("Hold the line.");
        var panel = testCase.makePanel(source);
        panel.revealed = 9;
        compare(panel.revealed, 9);
        source.text = "The right flank is breaking.";
        wait(1);
        compare(panel.revealed, A11y.reducedMotion ? 9999 : 0, "the typewriter kept the previous message's progress");
        panel.destroy();
        source.destroy();
    }

    function test_the_panel_reads_the_text_it_reveals() {
        var source = testCase.makeSource("Advance.");
        var panel = testCase.makePanel(source);
        compare(panel.bodyText, "Advance.");
        panel.destroy();
        source.destroy();
    }

    function test_the_commander_is_shown_live_and_talks_while_his_line_is_spoken() {
        var source = testCase.makeSource("Advance.");
        source.speaker_id = "carthage_sword_commander";
        source.pose = "dismissive";
        var panel = testCase.makePanel(source);
        var portrait = findChild(panel, "commanderPortrait");
        verify(portrait !== null, "the commander portrait was not created");
        compare(portrait.troopType, "carthage_sword_commander", "the portrait must draw the speaking commander's own unit");
        compare(portrait.nation, "carthage");
        compare(portrait.pose, "dismissive");
        compare(portrait.speaking, true, "a shown message must put the commander on screen");
        compare(portrait.talking, !A11y.reducedMotion, "the commander should talk while his line is spoken");
        panel.revealed = source.text.length;
        compare(portrait.talking, !A11y.reducedMotion, "he speaks at a speaking pace, not at the pace the text is typed");
        panel.speakingLine = false;
        compare(portrait.talking, false, "the commander should close his mouth when the line is over");
        source.speaker_id = "roman_field_commander";
        wait(1);
        compare(portrait.troopType, "roman_field_commander", "a new speaker must bring his own unit");
        panel.destroy();
        source.destroy();
    }

    function test_a_new_line_starts_him_talking_again() {
        var source = testCase.makeSource("Advance.");
        var panel = testCase.makePanel(source);
        panel.speakingLine = false;
        source.text = "Hold the ridge until the cavalry returns.";
        wait(1);
        compare(panel.speakingLine, true, "a new line must start the commander talking again");
        verify(panel.speechMilliseconds >= 1600, "even a short line is spoken for a moment");
        verify(panel.speechMilliseconds <= 9000, "a long line must not keep his mouth moving for ever");
        panel.destroy();
        source.destroy();
    }

    function test_the_same_line_said_again_is_typed_and_spoken_again() {
        var source = testCase.makeSource("Hold the line.");
        var panel = testCase.makePanel(source);
        source.active = false;
        panel.revealed = 9;
        panel.speakingLine = false;
        source.active = true;
        compare(panel.revealed, A11y.reducedMotion ? 9999 : 0, "the line stood there in full before he said it");
        compare(panel.speakingLine, true, "he must talk when he says the same line again");
        panel.destroy();
        source.destroy();
    }

    function test_what_he_said_stays_on_the_panel_while_it_fades_out() {
        var source = testCase.makeSource("Hold the line.");
        var panel = testCase.makePanel(source);
        panel.revealed = 9;
        source.active = false;
        wait(1);
        compare(panel.revealed, 9, "his words must not vanish before the panel does");
        panel.destroy();
        source.destroy();
    }

    function test_a_hidden_message_takes_the_commander_off_screen() {
        var source = testCase.makeSource("Advance.");
        var panel = testCase.makePanel(source);
        var portrait = findChild(panel, "commanderPortrait");
        verify(portrait !== null, "the commander portrait was not created");
        source.active = false;
        wait(1);
        compare(portrait.speaking, false, "a hidden message must not keep rendering the commander");
        compare(portrait.talking, false);
        panel.destroy();
        source.destroy();
    }

    function test_a_panel_that_has_faded_away_lets_clicks_through() {
        var source = testCase.makeSource("Advance.");
        var stage = stageComponent.createObject(testCase, {
                "source": source
            });
        verify(stage !== null, "the stage was not created");
        wait(1);
        mouseClick(stage, 60, 60);
        compare(stage.clicks, 0, "the panel is not on top of the ground: the test proves nothing");
        compare(source.dismissed, 1, "a click on the panel must dismiss him");
        source.active = false;
        tryCompare(stage.panel, "opacity", 0, 5000, "the panel did not fade away");
        mouseClick(stage, 60, 60);
        compare(stage.clicks, 1, "a panel nobody can see swallowed an order");
        stage.destroy();
        source.destroy();
    }

    function test_painted_art_holds_the_frame_until_the_live_bust_is_drawn() {
        var source = testCase.makeSource("Advance.");
        source.speaker_id = "carthage_sword_commander";
        var panel = testCase.makePanel(source);
        var portrait = findChild(panel, "commanderPortrait");
        var painted = findChild(panel, "commanderPaintedPortrait");
        verify(portrait !== null, "the commander portrait was not created");
        verify(painted !== null, "the painted stand-in was not created");
        if (!portrait.live) {
            verify(String(painted.source).indexOf("carthage_sword_commander") !== -1, "the stand-in should be the speaker's painted art, got " + painted.source);
            compare(painted.visible, true, "the frame must not be empty before the live bust arrives");
        } else {
            compare(painted.visible, false, "the painted art must step aside for the live commander");
        }
        panel.destroy();
        source.destroy();
    }

    function test_a_speaker_without_art_falls_back_to_the_commander_glyph() {
        var source = testCase.makeSource("Advance.");
        source.speaker_id = "nobody_we_know";
        var panel = testCase.makePanel(source);
        var glyph = findChild(panel, "commanderPortraitGlyph");
        verify(glyph !== null, "the fallback glyph was not created");
        tryCompare(glyph, "visible", true, 2000, "a speaker with no unit and no painted art should show the glyph");
        panel.destroy();
        source.destroy();
    }

    function test_an_ally_line_is_tagged_and_an_enemy_line_is_not() {
        var source = testCase.makeSource("Hold the flank.");
        var panel = testCase.makePanel(source);
        var tag = findChild(panel, "commanderAllyTag");
        verify(tag !== null, "the ally tag was not created");
        compare(tag.visible, false, "an enemy line must not carry the ally tag");
        source.relationship = "ally";
        wait(1);
        compare(tag.visible, true, "an ally line must carry the ally tag");
        verify(tag.text.length > 0, "the ally tag must say something");
        panel.destroy();
        source.destroy();
    }

    function test_the_players_own_commander_is_not_tagged_as_an_ally() {
        var source = testCase.makeSource("Sixty men and a shrine.");
        source.relationship = "own";
        var panel = testCase.makePanel(source);
        var tag = findChild(panel, "commanderAllyTag");
        verify(tag !== null, "the ally tag was not created");
        compare(tag.visible, false, "the player's own commander must not be labelled an ally");
        panel.destroy();
        source.destroy();
    }

    function test_a_plain_line_offers_no_request_buttons() {
        var source = testCase.makeSource("Hold the flank.");
        var panel = testCase.makePanel(source);
        var row = findChild(panel, "commanderRequestRow");
        verify(row !== null, "the request row was not created");
        compare(row.visible, false, "a line that asks for nothing must not show Send/Decline");
        panel.destroy();
        source.destroy();
    }

    function test_an_ally_plea_offers_send_and_decline_and_both_dismiss() {
        var source = testCase.makeSource("Send me 100 food.");
        source.relationship = "ally";
        source.request = {
            "owner_id": 3,
            "owner_name": "CPU III",
            "resource": "food",
            "resource_label": "food",
            "amount": 100
        };
        var panel = testCase.makePanel(source);
        var row = findChild(panel, "commanderRequestRow");
        compare(row.visible, true, "an ally plea must show the Send/Decline row");
        var send = findChild(panel, "commanderRequestSend");
        verify(send.text.indexOf("100") >= 0, "the Send button must name the amount: " + send.text);
        answeredSpy.target = panel;
        answeredSpy.clear();
        panel.answer_request(false);
        compare(answeredSpy.count, 1);
        compare(answeredSpy.signalArguments[0][0], false);
        compare(source.dismissed, 1, "declining must close the message");
        panel.answer_request(true);
        compare(answeredSpy.signalArguments[1][0], true);
        compare(source.dismissed, 2, "sending must close the message");
        source.active = false;
        compare(panel.asking, true, "the buttons must not vanish before the panel does");
        panel.answer_request(true);
        compare(answeredSpy.count, 2, "a click on the fading panel must not send the goods twice");
        panel.destroy();
        source.destroy();
    }

    SignalSpy {
        id: answeredSpy

        signalName: "requestAnswered"
    }

    Component {
        id: sourceComponent

        QtObject {
            property bool active: true
            property string text: ""
            property string nation: "carthage"
            property string relationship: "enemy"
            property string speaker_id: "hannibal"
            property string pose: "neutral"
            property string speaker_name: "Hannibal"
            property string speaker_role: "Commander"
            property real duration: 4
            property bool holds_outcome: false
            property var request: ({})
            property int dismissed: 0

            function dismiss() {
                dismissed += 1;
            }
        }
    }

    Component {
        id: panelComponent

        CommanderMessagePanel {
        }
    }

    // As the battle holds him: over the ground, with a say of its own in when he is
    // to be seen.
    Component {
        id: stageComponent

        MouseArea {
            id: stage

            property int clicks: 0
            property alias source: stagePanel.source
            property alias panel: stagePanel

            anchors.fill: parent
            onClicked: stage.clicks += 1

            CommanderMessagePanel {
                id: stagePanel

                visible: stage.enabled
            }
        }
    }
}
