import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// A man's life as a row of battlements. Every block is a tenth of it, the last one is
// worn down, and rubble lies where the others stood. What a blow has just knocked off
// stays red for a moment.
Item {
    id: row

    property real value: 0
    // Whose life this is. The next man's is read off, he has not lost it.
    property int subject: 0
    property string nation: ""
    property real unit: 1
    // The blocks stand to the right and fall from the left.
    property bool mirrored: false
    readonly property int count: 10

    // Where the row stands, and what still hangs over it.
    property real level: 0
    property real trail: 0
    // What was read last, and of whom.
    property real _goal: 0
    property int _subject: -1

    implicitWidth: count * 30 * unit
    implicitHeight: 35 * unit

    // Value and subject arrive one by one, so they are read together once both are in.
    onValueChanged: Qt.callLater(read)
    onSubjectChanged: Qt.callLater(read)
    Component.onCompleted: read()

    function read() {
        const next = Math.max(0, Math.min(1, value));
        const same = subject === _subject;
        const fell = same && next < _goal;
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

        target: row
        property: "level"
        to: row._goal
        duration: Design.Motion.fast
        easing.type: Design.Motion.standardEasing
    }

    SequentialAnimation {
        id: drain

        PauseAnimation {
            duration: 420
        }

        NumberAnimation {
            target: row
            property: "trail"
            to: row._goal
            duration: Design.Motion.reducedMotion ? 0 : 480
            easing.type: Design.Motion.exitEasing
        }
    }

    Repeater {
        model: row.count

        delegate: Item {
            id: place

            required property int index
            // How much of this tenth he has, and how much of it he had a moment ago.
            readonly property real standing: Math.max(0, Math.min(1, row.level * row.count - index))
            readonly property real stood: Math.max(standing, Math.min(1, row.trail * row.count - index))

            function tall(share) {
                return share > 0 ? (9 + 26 * share) * row.unit : 0;
            }

            x: (row.mirrored ? row.count - 1 - index : index) * 30 * row.unit
            width: 31 * row.unit
            height: 35 * row.unit

            Image {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 14 * row.unit
                source: WallStyle.rubble(row.nation)
                mipmap: true
                mirror: place.index % 2 === 1
                visible: place.standing === 0 && row.subject !== 0
            }

            Rectangle {
                anchors.bottom: parent.bottom
                anchors.horizontalCenter: parent.horizontalCenter
                width: 28 * row.unit
                height: place.tall(place.stood)
                visible: place.stood > place.standing
                color: WallStyle.paint
                opacity: 0.75
            }

            // The front, worn down from above, and the top of the block on it.
            Item {
                anchors.bottom: parent.bottom
                width: parent.width
                height: Math.max(0, place.tall(place.standing) - 8 * row.unit)
                clip: true

                Image {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 35 * row.unit
                    source: WallStyle.block(row.nation)
                    mipmap: true
                }
            }

            Image {
                y: parent.height - place.tall(place.standing)
                width: parent.width
                height: 9 * row.unit
                visible: place.standing > 0
                source: WallStyle.block(row.nation)
                sourceClipRect: Qt.rect(0, 0, 62, 18)
                mipmap: true
            }
        }
    }
}
