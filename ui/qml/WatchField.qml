import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

Item {
    id: root

    required property var projector
    required property var tale
    property real leftInset: 0
    property real rightInset: 0
    property bool reading: false
    readonly property bool sonAlive: !!tale.titus && tale.titus.x !== undefined
    readonly property bool gathering: !!tale.muster && tale.muster.x !== undefined
    readonly property int stage: !sonAlive ? 0 : (gathering ? 2 : 1)
    property int spoken: 0
    // Companions march behind Fabius and are often outside the camera.
    readonly property string companionLine: !sonAlive || !speech.running || reading ? "" : (spoken === 1 ? qsTr("Titus · Father said you’d come back for us.") : qsTr("Titus · Father stood watch here. He never told me why."))
    readonly property var points: {
        var list = [];
        if (sonAlive)
            list.push({
                    "position": tale.titus,
                    "label": qsTr("Titus"),
                    "son": true
                });
        if (gathering)
            list.push({
                    "position": tale.muster,
                    "label": tale.sounded ? qsTr("Iron Way · %1/%2").arg(tale.present).arg(tale.total) : qsTr("Iron Way · Rally")
                });
        var stones = tale.stones || [];
        for (var i = 0; i < stones.length; ++i)
            list.push({
                    "position": stones[i],
                    "label": qsTr("Burial stone"),
                    "stone": true
                });
        return list;
    }

    enabled: false
    onStageChanged: {
        if (stage === 0) {
            speech.stop();
            spoken = 0;
        }
    }

    // Leave the commander's line clear, including the first seconds of a rescue.
    Timer {
        interval: 1800
        running: root.visible && root.stage > root.spoken && !root.reading
        onTriggered: {
            root.spoken = root.stage;
            speech.restart();
        }
    }

    Timer {
        id: speech

        interval: 6500
    }

    Repeater {
        model: root.visible ? root.points.length : 0

        delegate: Item {
            id: marker

            required property int index
            readonly property var entry: root.points[index] || ({})
            readonly property var pos: entry.position
            readonly property var screen: {
                if (!pos || !root.projector || !root.projector.ready)
                    return null;
                var tick = root.projector.tick;
                return root.projector.project(pos.x, pos.y + (entry.son ? 2.4 : 1.7), pos.z);
            }

            visible: screen !== null && x >= root.leftInset && x + width <= root.width - root.rightInset && y > root.projector.topInset && y + height < root.height - root.projector.bottomInset
            x: screen ? Math.round(screen.x - width / 2) : 0
            y: screen ? Math.round(screen.y - height) : 0
            width: title.width + 12
            height: title.height + 12

            Text {
                id: title

                anchors.horizontalCenter: parent.horizontalCenter
                text: marker.entry.label || ""
                width: Math.min(implicitWidth, Design.A11y.scaled(226))
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
                style: Text.Outline
                styleColor: Design.Theme.limewashEdge
                color: marker.entry.son ? Design.Theme.limewashGood : Design.Theme.limewash
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.caption
                font.bold: true
            }

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                width: marker.entry.stone ? parent.width : 6
                height: marker.entry.stone ? 4 : 6
                rotation: marker.entry.stone ? 0 : 45
                color: marker.entry.stone ? Design.Theme.limewashEdge : title.color

                Rectangle {
                    visible: !!marker.entry.stone
                    width: parent.width * Math.min(1, marker.pos ? marker.pos.work || 0 : 0)
                    height: parent.height
                    color: Design.Theme.limewashGood
                }
            }
        }
    }
}
