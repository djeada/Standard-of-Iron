import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// Whatever comes and goes with the fight. It goes softly, and until it has gone it
// keeps the last thing it had to say.
Item {
    id: passing

    // What there is to say now, or null when there is nothing.
    property var says: null
    // What is on the screen.
    property var said: ({})
    property int comes: Design.Motion.fast
    property int goes: Design.Motion.normal

    onSaysChanged: {
        if (says)
            said = says;
    }
    opacity: says ? 1 : 0
    visible: opacity > 0

    Behavior on opacity  {
        id: turn

        NumberAnimation {
            duration: turn.targetValue > 0 ? passing.comes : passing.goes
        }
    }
}
