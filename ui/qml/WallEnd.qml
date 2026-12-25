import QtQuick 2.15

// A wall ends in two broken courses. It stands beside the last stone.
Item {
    id: end

    property string nation: ""
    property real unit: 1
    // The end on the left of a wall.
    property bool leftward: false

    implicitWidth: 74 * unit
    implicitHeight: 72 * unit

    Repeater {
        model: 2

        delegate: Image {
            required property int index
            readonly property bool near: index === 0

            y: end.height - height
            x: end.leftward ? end.width - (near ? 48 : 74) * end.unit : (near ? 0 : 48) * end.unit
            width: (near ? 48 : 26) * end.unit
            height: (near ? 72 : 44) * end.unit
            source: WallStyle.stone(end.nation, index + 1)
            // Two pixels of the picture are one unit, but for the face, which is drawn lower.
            sourceClipRect: Qt.rect(near !== end.leftward ? 0 : 340, 0, 100, near ? 152 : 93)
            mipmap: true
        }
    }
}
