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

    function test_speech_animation_is_owned_by_the_portrait() {
        var source = testCase.makeSource("Advance.");
        var panel = testCase.makePanel(source);
        var portrait = findChild(panel, "commanderPortrait");
        verify(portrait !== null, "the commander portrait was not created");
        compare(portrait.talking, !A11y.reducedMotion, "the portrait should animate while text arrives");
        panel.revealed = source.text.length;
        compare(portrait.talking, false, "the portrait should close its mouth when the line is complete");
        panel.destroy();
        source.destroy();
    }

    function test_the_speaker_is_shown_in_his_painted_portrait() {
        var source = testCase.makeSource("Advance.");
        source.speaker_id = "carthage_sword_commander";
        var panel = testCase.makePanel(source);
        var portrait = findChild(panel, "commanderPortrait");
        verify(portrait !== null, "the commander portrait was not created");
        verify(String(portrait.source).indexOf("carthage_sword_commander") !== -1, "the portrait should be the speaker's painted art, got " + portrait.source);
        source.speaker_id = "roman_field_commander";
        wait(1);
        verify(String(portrait.source).indexOf("roman_field_commander") !== -1, "a new speaker should bring his own art");
        panel.destroy();
        source.destroy();
    }

    function test_a_speaker_without_art_falls_back_to_the_commander_glyph() {
        var source = testCase.makeSource("Advance.");
        source.speaker_id = "nobody_we_know";
        var panel = testCase.makePanel(source);
        var glyph = findChild(panel, "commanderPortraitGlyph");
        verify(glyph !== null, "the fallback glyph was not created");
        compare(glyph.visible, true, "a speaker with no painted art should show the glyph");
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
}
