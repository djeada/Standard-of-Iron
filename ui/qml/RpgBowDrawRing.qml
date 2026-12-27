import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

RpgPassing {
    id: drawRing
    objectName: "rpgBowDrawRing"

    required property var hud

    anchors.centerIn: parent
    width: hud.scaled(82)
    height: width
    comes: 0
    goes: Design.Motion.fast
    says: {
        if (!hud.bowStance || hud.equipmentOpen || hud.plantingFlag)
            return null;
        if (hud.status_value("bow_relaxed", false))
            return {
                "relaxed": true
            };
        if (!hud.bowDrawing)
            return null;
        const amount = hud.bowStrained ? hud.status_value("bow_hold_remaining", 1) : hud.status_value("bow_draw_progress", 0);
        return {
            "progress": Math.max(0, Math.min(1, Number(amount))),
            "full": hud.bowFullDraw,
            "strained": hud.bowStrained
        };
    }

    // Leave the target and the four spread marks clear. The two limbs
    // fill towards the tips on draw, then empty as the arm tires.
    Canvas {
        anchors.fill: parent
        antialiasing: true
        visible: !drawRing.said.relaxed

        readonly property real progress: drawRing.said.progress || 0
        readonly property color ink: drawRing.said.strained ? hud.ember : (drawRing.said.full ? hud.ochre : hud.lime)

        onProgressChanged: requestPaint()
        onInkChanged: requestPaint()
        onVisibleChanged: requestPaint()

        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            const center = width * 0.5;
            const radius = center - hud.scaled(5);
            const start = 0.405 * Math.PI;
            const sweep = 0.31 * Math.PI;
            const stroke = Math.max(2, hud.scaled(3));
            ctx.lineCap = "round";
            for (let side of [-1, 1]) {
                const from = side === 1 ? start : Math.PI - start;
                ctx.lineWidth = stroke + 2;
                ctx.strokeStyle = hud.shade(hud.iron, 0.82);
                ctx.beginPath();
                ctx.arc(center, center, radius, from, from - side * sweep, side === 1);
                ctx.stroke();
                if (progress > 0) {
                    ctx.lineWidth = stroke;
                    ctx.strokeStyle = ink;
                    ctx.beginPath();
                    ctx.arc(center, center, radius, from, from - side * sweep * progress, side === 1);
                    ctx.stroke();
                }
            }
        }
    }

    Lime {
        objectName: "rpgBowPrompt"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.bottom
        anchors.topMargin: hud.scaled(2)
        visible: text.length > 0
        text: {
            if (drawRing.said.relaxed)
                return qsTranslate("RpgFpvOverlay", "Release to reset");
            if (drawRing.said.strained)
                return qsTranslate("RpgFpvOverlay", "Straining");
            return drawRing.said.full ? qsTranslate("RpgFpvOverlay", "Release") : "";
        }
        color: drawRing.said.strained || drawRing.said.relaxed ? hud.ember : hud.ochre
        font.pixelSize: hud.fontSize(Design.Typography.label)
    }
}
