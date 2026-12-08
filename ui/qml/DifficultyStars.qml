import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design

// The mark of a won battle: one star for each preset up to the hardest it was won
// on. Nothing is drawn for a battle still to be won, and a win with no recorded
// difficulty gets a tick, not stars it may not have earned.
Row {
    id: root

    property bool completed: false
    property string difficulty_id: ""
    property int star_size: Design.Metrics.iconSmall

    readonly property int total: DifficultyCatalog.entries.length
    readonly property int earned: root.completed ? DifficultyCatalog.rank_for(root.difficulty_id) + 1 : 0
    readonly property string description: {
        if (!root.completed)
            return "";
        return root.earned > 0 ? qsTr("Cleared on %1").arg(DifficultyCatalog.name_for(root.difficulty_id)) : qsTr("Cleared");
    }

    visible: root.completed
    spacing: Design.Metrics.space2

    Accessible.role: Accessible.StaticText
    Accessible.name: root.description

    Repeater {
        model: root.earned > 0 ? root.total : 0

        delegate: Canvas {
            id: star

            required property int index

            readonly property bool lit: star.index < root.earned
            readonly property color tone: Design.Theme.accent

            width: root.star_size
            height: root.star_size
            onLitChanged: requestPaint()
            onToneChanged: requestPaint()
            onPaint: {
                var ctx = getContext("2d");
                ctx.reset();
                var outer = width / 2 - 0.5;
                var inner = outer * 0.45;
                ctx.translate(width / 2, height / 2 + outer * 0.05);
                ctx.beginPath();
                for (var point = 0; point < 10; ++point) {
                    var radius = point % 2 === 0 ? outer : inner;
                    var angle = -Math.PI / 2 + point * Math.PI / 5;
                    ctx.lineTo(radius * Math.cos(angle), radius * Math.sin(angle));
                }
                ctx.closePath();
                if (star.lit) {
                    ctx.fillStyle = star.tone;
                    ctx.fill();
                } else {
                    ctx.strokeStyle = Qt.alpha(star.tone, 0.45);
                    ctx.lineWidth = 1;
                    ctx.stroke();
                }
            }
        }
    }

    Text {
        visible: root.completed && root.earned === 0
        text: "✓"
        color: Design.Theme.success
        font.pixelSize: root.star_size
        font.bold: true
    }

    HoverHandler {
        id: hover
    }

    ToolTip.visible: hover.hovered && root.completed
    ToolTip.delay: Design.Metrics.tooltipDelay
    ToolTip.text: root.description
}
