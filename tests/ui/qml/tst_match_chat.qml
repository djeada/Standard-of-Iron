import QtQuick 2.15
import QtTest 1.15
import StandardOfIron.Design 1.0
import "../../../ui/qml"

TestCase {
    id: testCase

    name: "MatchChat"
    when: windowShown
    width: 640
    height: 480
    visible: true

    Component {
        id: sessionComponent

        QtObject {
            property var chat: []
            property var said: []

            function say(text) {
                said = said.concat([text]);
            }
        }
    }

    Component {
        id: chatComponent

        MatchChat {
            width: 420
            shortcut_hint: "Shift+Return"
        }
    }

    function line(id, name, text) {
        return {
            "id": id,
            "owner": 2,
            "name": name,
            "text": text,
            "local": false
        };
    }

    function make(session) {
        var chat = createTemporaryObject(chatComponent, testCase, {
                "session": session
            });
        verify(chat !== null, "the match chat was not created");
        waitForRendering(chat);
        return chat;
    }

    function open(chat) {
        chat.open_chat();
        var input = findChild(chat, "chatInput");
        tryCompare(input, "activeFocus", true);
        return input;
    }

    function test_enter_sends_the_message_and_closes_the_line() {
        var session = createTemporaryObject(sessionComponent, testCase);
        var chat = make(session);
        var closed = createTemporaryQmlObject('import QtTest 1.15; SignalSpy { signalName: "closed" }', testCase);
        closed.target = chat;
        var input = open(chat);
        input.text = "  hold the ford  ";
        keyClick(Qt.Key_Return);
        compare(session.said, ["hold the ford"]);
        compare(chat.open, false);
        compare(closed.count, 1);
    }

    function test_escape_closes_without_sending() {
        var session = createTemporaryObject(sessionComponent, testCase);
        var chat = make(session);
        var input = open(chat);
        input.text = "never mind";
        keyClick(Qt.Key_Escape);
        compare(session.said, []);
        compare(chat.open, false);
    }

    function test_an_empty_line_is_not_sent() {
        var session = createTemporaryObject(sessionComponent, testCase);
        var chat = make(session);
        open(chat);
        keyClick(Qt.Key_Return);
        compare(session.said, []);
        compare(chat.open, false);
    }

    function strip(chat) {
        return findChild(chat, "matchChatRecent");
    }

    function test_the_newest_message_stays_on_screen_while_closed() {
        var session = createTemporaryObject(sessionComponent, testCase);
        var chat = make(session);
        chat.line_lifetime = 100;
        compare(strip(chat).visible, false);
        session.chat = [line(1, "Guest", "attack the north gate")];
        compare(chat.fresh, true);
        compare(strip(chat).visible, true);
        session.chat = session.chat.concat([line(2, "Guest", "now")]);
        compare(chat.shown_lines.length, 2);
        tryCompare(chat, "fresh", false);
        compare(strip(chat).visible, true);
        compare(chat.shown_lines.length, 1);
        compare(chat.shown_lines[0].text, "now");
        compare(chat.open, false);
    }

    function test_what_was_said_in_the_lobby_is_not_carried_into_the_battle() {
        var session = createTemporaryObject(sessionComponent, testCase);
        var chat = createTemporaryObject(chatComponent, testCase, {
                "session": session,
                "in_battle": false
            });
        session.chat = [line(1, "Host", "said in the lobby")];
        chat.in_battle = true;
        compare(chat.shown_lines.length, 0);
        compare(chat.fresh, false);
        session.chat = session.chat.concat([line(2, "Guest", "incoming")]);
        compare(chat.shown_lines.length, 1);
        compare(chat.shown_lines[0].text, "incoming");
    }

    function test_clicking_the_message_opens_the_chat() {
        var session = createTemporaryObject(sessionComponent, testCase);
        var chat = make(session);
        session.chat = [line(1, "Guest", "hello")];
        waitForRendering(chat);
        mouseClick(strip(chat));
        compare(chat.open, true);
    }
}
