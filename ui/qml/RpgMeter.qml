import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// A gauge of the commander's own: a groove cut into the plate and filled, with
// notches to read it by. With `trails` set, what a blow took hangs behind the
// fill for a moment before it drains. `alarm` (0..1) lights the groove's rim
// when the thing it measures has run out.
Item {
    id: meter

    property real value: 0.0
    // Whose measure this is. The next man's is read off, not fallen to.
    property int subject: 0
    property color fillColor: Design.Theme.danger
    property real alarm: 0.0
    property int segments: 0
    property bool trails: false
    property bool crest: true
    property bool starved: false

    // Where the fill stands, and what still hangs behind it.
    property real level: 0.0
    property real trail: 0.0
    // What was read last, and of whom.
    property real _goal: 0.0
    property int _subject: -1

    implicitHeight: Math.max(6, Design.Metrics.space8)

    // Value and subject arrive one by one, so they are read together once both are in.
    onValueChanged: Qt.callLater(read)
    onSubjectChanged: Qt.callLater(read)
    Component.onCompleted: read()

    function read() {
        var next = Math.max(0.0, Math.min(1.0, value));
        var same = subject === _subject;
        var fell = same && next < _goal;
        _goal = next;
        _subject = subject;
        fill.restart();
        if (!same)
            fill.complete();
        if (fell) {
            drain.restart();
        } else if (!same || next >= trail) {
            drain.stop();
            trail = next;
        }
    }

    NumberAnimation {
        id: fill

        target: meter
        property: "level"
        to: meter._goal
        duration: Design.Motion.fast
        easing.type: Design.Motion.standardEasing
    }

    SequentialAnimation {
        id: drain

        PauseAnimation {
            duration: 420
        }

        NumberAnimation {
            target: meter
            property: "trail"
            to: meter._goal
            duration: Design.Motion.reducedMotion ? 0 : 480
            easing.type: Design.Motion.exitEasing
        }
    }

    Design.IronPlate {
        anchors.fill: parent
        fill: Design.Theme.backgroundDeep
        recessed: true
        grain: 0
        chamfer: 0
    }

    Item {
        id: channel

        anchors.fill: parent
        anchors.margins: 2
        clip: true

        Rectangle {
            visible: meter.trails && meter.trail > meter.level
            width: channel.width * meter.trail
            height: channel.height
            color: Qt.alpha(meter.fillColor, 0.3)
        }

        Rectangle {
            width: channel.width * meter.level
            height: channel.height
            opacity: meter.starved ? 0.55 : 1.0

            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: meter.crest ? Qt.lighter(meter.fillColor, 1.28) : Design.Theme.sheenTop(meter.fillColor)
                }

                GradientStop {
                    position: 1
                    color: Design.Theme.sheenBottom(meter.fillColor)
                }
            }
        }

        Repeater {
            model: Math.max(0, meter.segments - 1)

            delegate: Rectangle {
                required property int index

                x: Math.round(channel.width * (index + 1) / meter.segments)
                width: 2
                height: channel.height
                color: Qt.rgba(0, 0, 0, 0.62)
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: opacity > 0
        opacity: meter.alarm
        color: "transparent"
        border.width: Design.Metrics.borderFocus
        border.color: Design.Theme.danger
    }
}
