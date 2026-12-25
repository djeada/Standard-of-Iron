import QtQuick 2.15

// One of the little men, houses or goods on the wall. What is ready is painted; what is
// not is bare white plaster and is painted from the feet up as it comes along.
// The item stands with its feet at the bottom centre.
Item {
    id: root

    // The group and the name, as in "orders/attack".
    property string picture: ""
    property string nation: ""
    property real unit: 1
    property real painted: 1
    // Shown for a thing that has no miniature.
    property url otherwise: ""

    // The pictures are made twice as large as they are shown on a screen 1440 high.
    readonly property real shrink: unit / 2
    readonly property Image sheet: finished.source.toString() !== "" ? finished : plaster
    readonly property bool missing: sheet.status === Image.Error || picture === ""
    // The part of the picture under the feet: a foot forward, the end of a shadow.
    readonly property real below_feet: 24 * shrink
    readonly property real share: Math.max(0, Math.min(1, painted))

    implicitWidth: missing ? 64 * unit : sheet.implicitWidth * shrink
    implicitHeight: missing ? 64 * unit : sheet.implicitHeight * shrink
    width: implicitWidth
    height: implicitHeight

    Item {
        width: root.width
        height: root.height * (1 - root.share)
        clip: root.share > 0
        visible: root.share < 1

        Image {
            id: plaster

            width: root.width
            height: root.height
            source: root.share < 1 && root.picture !== "" ? WallStyle.picture(root.picture, root.nation, true) : ""
            mipmap: true
        }
    }

    Item {
        anchors.bottom: parent.bottom
        width: root.width
        height: root.height * root.share
        clip: root.share < 1
        visible: root.share > 0

        Image {
            id: finished

            anchors.bottom: parent.bottom
            width: root.width
            height: root.height
            source: root.share > 0 && root.picture !== "" ? WallStyle.picture(root.picture, root.nation, false) : ""
            mipmap: true
        }
    }

    Image {
        anchors.fill: parent
        visible: root.missing
        source: root.missing ? root.otherwise : ""
        fillMode: Image.PreserveAspectFit
        opacity: root.share < 1 ? 0.5 : 1
        mipmap: true
    }
}
