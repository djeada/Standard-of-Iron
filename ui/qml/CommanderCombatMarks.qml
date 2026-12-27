import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

Item {
    id: root

    property var commander: null
    property var projector: null
    readonly property real viewportScale: Math.max(0.85, Math.min(1.6, height / 900))
    readonly property real unit: viewportScale * Design.A11y.uiScale
    readonly property int badgeWidth: Math.round(78 * unit)
    readonly property int badgeHeight: Math.round(27 * unit)
    readonly property int gap: Math.round(5 * unit)

    enabled: false
    Accessible.ignored: true

    function layoutMarks() {
        if (!visible || !projector || !projector.ready || !commander || !commander.battle_marks)
            return [];
        const visibleMarks = [];
        const placed = [];
        const top = projector.topInset + gap;
        const bottom = height - projector.bottomInset;
        for (const mark of commander.battle_marks()) {
            const point = projector.project(mark.x, mark.y, mark.z);
            if (point && point.x >= 0 && point.x <= width && point.y >= top && point.y <= bottom)
                visibleMarks.push({
                        "point": point,
                        "mark": mark
                    });
        }
        // Keep the leaders on the outside of a close duel, even when the
        // commanders trade sides. Use allegiance to break a projected tie.
        for (const current of visibleMarks) {
            const point = current.point;
            const mark = current.mark;
            let right = mark.enemy;
            let nearest = 2 * (badgeWidth + gap);
            for (const other of visibleMarks) {
                if (other === current || Math.abs(other.point.y - point.y) >= 2 * badgeHeight)
                    continue;
                const dx = point.x - other.point.x;
                if (Math.abs(dx) < nearest) {
                    nearest = Math.abs(dx);
                    right = nearest < 1 ? mark.enemy : dx > 0;
                }
            }
            const preferred = right ? point.x + gap : point.x - badgeWidth - gap;
            const left = Math.round(Math.max(gap, Math.min(width - badgeWidth - gap, preferred)));
            let y = Math.round(point.y - badgeHeight - gap * 3);
            // Work upward a row at a time until both the title and its border clear.
            const overlaps = other => Math.abs(other.left - left) < badgeWidth + gap && Math.abs(other.top - y) < badgeHeight + gap;
            while (y >= top && placed.some(overlaps))
                y -= badgeHeight + gap;
            if (y >= top)
                placed.push({
                        "left": left,
                        "top": y,
                        "anchorX": point.x,
                        "anchorY": point.y,
                        "hits": mark.hits,
                        "enemy": mark.enemy,
                        "health": mark.health
                    });
        }
        return placed;
    }

    readonly property var placements: {
        if (projector)
            projector.tick;
        return layoutMarks();
    }

    // Put every leader below every plate, including stacked allies.
    Repeater {
        model: root.placements.length
        delegate: Rectangle {
            required property int index
            readonly property var mark: root.placements[index] || null
            readonly property real dx: mark ? mark.anchorX - x : 0
            readonly property real dy: mark ? mark.anchorY - y : 0
            x: mark ? mark.left + Math.max(0.18 * root.badgeWidth, Math.min(0.82 * root.badgeWidth, mark.anchorX - mark.left)) : 0
            y: mark ? mark.top + root.badgeHeight - 2 : 0
            width: Math.hypot(dx, dy)
            height: Math.max(2, root.unit * 3)
            color: mark && mark.enemy ? Design.Theme.limewashBad : Design.Theme.limewash
            border.color: Design.Theme.limewashEdge
            transformOrigin: Item.Left
            rotation: Math.atan2(dy, dx) * 180 / Math.PI
            antialiasing: true
        }
    }

    Repeater {
        model: root.placements.length
        delegate: Item {
            id: crest
            required property int index
            readonly property var mark: root.placements[index] || null
            readonly property color ink: mark && mark.enemy ? Design.Theme.limewashBad : Design.Theme.limewash
            objectName: "commanderCrest" + index
            visible: mark !== null
            width: root.badgeWidth
            height: root.badgeHeight
            x: mark ? mark.left : 0
            y: mark ? mark.top : 0

            Lime {
                anchors.bottom: life.top
                text: Design.Icons.commander
                font.pixelSize: Design.Typography.display(19 * root.viewportScale)
                color: crest.ink
            }

            Row {
                anchors.right: parent.right
                anchors.bottom: life.top
                anchors.bottomMargin: root.gap
                spacing: root.gap
                // Only the blows that landed.
                Repeater {
                    model: crest.mark ? Math.min(4, crest.mark.hits) : 0
                    delegate: Rectangle {
                        required property int index
                        width: Math.round(7 * root.unit)
                        height: width
                        rotation: 45
                        antialiasing: true
                        color: Design.Theme.limewash
                        border.color: Design.Theme.limewashEdge
                    }
                }
            }

            // His life, as on the wall: ten battlements, of which the lost ones are missing.
            Rectangle {
                id: life

                anchors.bottom: parent.bottom
                width: parent.width
                height: Math.max(5, Math.round(8 * root.unit))
                color: Qt.alpha(Design.Theme.limewashEdge, 0.55)

                Item {
                    objectName: "commanderCrestHealth" + crest.index
                    width: Math.round(parent.width * (crest.mark ? Math.max(0, Math.min(1, crest.mark.health)) : 0))
                    height: parent.height
                    clip: true

                    Repeater {
                        model: 10
                        delegate: Rectangle {
                            required property int index
                            x: Math.round(index * life.width / 10) + 1
                            y: 1
                            width: Math.round((index + 1) * life.width / 10) - Math.round(index * life.width / 10) - 1
                            height: life.height - 2
                            color: crest.ink
                        }
                    }
                }
            }
        }
    }
}
