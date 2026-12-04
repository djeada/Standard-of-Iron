import QtQuick 2.15
import ".." as Design

// How each army's fortunes ran over the battle: one line per army, in its
// colour, for the measure picked by `metric` (men under arms, goods gathered,
// enemy men killed or own men lost). The local army's line is drawn heavier.
Item {
    id: root

    property var armies: []
    property string metric: "army"
    property string emptyText: qsTr("The battle was too short to chart.")

    readonly property real peak: {
        var top = 0;
        for (var i = 0; i < root.armies.length; ++i) {
            var points = root.armies[i].timeline || [];
            for (var j = 0; j < points.length; ++j)
                top = Math.max(top, Number(points[j][root.metric]) || 0);
        }
        return top;
    }
    readonly property real lastSeconds: {
        var last = 0;
        for (var i = 0; i < root.armies.length; ++i) {
            var points = root.armies[i].timeline || [];
            if (points.length > 0)
                last = Math.max(last, Number(points[points.length - 1].seconds) || 0);
        }
        return last;
    }
    readonly property bool charted: {
        for (var i = 0; i < root.armies.length; ++i) {
            if ((root.armies[i].timeline || []).length >= 2)
                return true;
        }
        return false;
    }
    readonly property real plotLeft: peakLabel.implicitWidth + Design.Metrics.space8
    readonly property real plotBottom: height - endLabel.implicitHeight - Design.Metrics.space4

    function colour_of(army) {
        if (army && army.accent)
            return String(army.accent);
        if (army && army.factionId)
            return String(Design.FactionTheme.accentFor(army.factionId));
        return String(Design.Theme.textSecondary);
    }

    function point_at(seconds, value) {
        var span = Math.max(1, root.lastSeconds);
        var top = Math.max(1, root.peak);
        var x = root.plotLeft + (root.width - root.plotLeft) * Math.min(1, seconds / span);
        var y = root.plotBottom - root.plotBottom * Math.min(1, value / top);
        return Qt.point(x, y);
    }

    implicitHeight: Design.A11y.scaled(150)
    Accessible.role: Accessible.Chart
    Accessible.name: qsTr("Course of the battle")

    onArmiesChanged: chart.requestPaint()
    onMetricChanged: chart.requestPaint()
    onWidthChanged: chart.requestPaint()
    onHeightChanged: chart.requestPaint()

    Canvas {
        id: chart

        objectName: "battleTimelineCanvas"
        anchors.fill: parent
        visible: root.charted
        onPaint: {
            var ctx = getContext("2d");
            ctx.reset();
            ctx.strokeStyle = String(Design.Theme.borderSubtle);
            ctx.lineWidth = 1;
            for (var g = 0; g <= 4; ++g) {
                var gy = Math.round(root.plotBottom * g / 4) + 0.5;
                ctx.beginPath();
                ctx.moveTo(root.plotLeft, gy);
                ctx.lineTo(root.width, gy);
                ctx.stroke();
            }
            for (var pass = 0; pass < 2; ++pass) {
                for (var i = 0; i < root.armies.length; ++i) {
                    var army = root.armies[i];
                    var local = army.isLocal === true;
                    if ((pass === 1) !== local)
                        continue;
                    var points = army.timeline || [];
                    if (points.length < 2)
                        continue;
                    ctx.strokeStyle = root.colour_of(army);
                    ctx.lineWidth = local ? 3 : 1.5;
                    ctx.globalAlpha = local ? 1.0 : 0.8;
                    ctx.beginPath();
                    for (var j = 0; j < points.length; ++j) {
                        var p = root.point_at(Number(points[j].seconds) || 0, Number(points[j][root.metric]) || 0);
                        if (j === 0)
                            ctx.moveTo(p.x, p.y);
                        else
                            ctx.lineTo(p.x, p.y);
                    }
                    ctx.stroke();
                }
            }
            ctx.globalAlpha = 1.0;
        }
    }

    Text {
        id: peakLabel

        objectName: "battleTimelinePeak"
        anchors.left: parent.left
        anchors.top: parent.top
        visible: root.charted
        text: Design.Numerals.grouped(Math.round(root.peak))
        color: Design.Theme.textDisabled
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.caption
    }

    Text {
        anchors.left: parent.left
        anchors.bottom: endLabel.top
        visible: root.charted
        text: "0"
        color: Design.Theme.textDisabled
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.caption
    }

    Text {
        id: endLabel

        anchors.right: parent.right
        anchors.bottom: parent.bottom
        visible: root.charted
        text: Design.Numerals.span(root.lastSeconds)
        color: Design.Theme.textDisabled
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.caption
    }

    Text {
        objectName: "battleTimelineEmpty"
        anchors.centerIn: parent
        width: parent.width
        visible: !root.charted
        text: root.emptyText
        color: Design.Theme.textDisabled
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.caption
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
    }
}
