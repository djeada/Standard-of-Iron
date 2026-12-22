import QtQuick 2.15
import ".." as Design

// A forged plate: the one surface the interface is cut from.
// It is drawn the way the object is made rather than outlined: the corners are
// clipped off at 45 degrees as a smith would dress a plate, the face carries the
// hammer grain of the iron, and the edges are lit like a bevel, pale where the
// light from above catches the upper lip and dark where the lower lip turns away.
// Nothing about it is a coloured line; the edge is shading.
// `recessed` turns the same plate into a cut-away well: the lighting flips so the
// upper lip throws shadow into it, which is how content sits *in* a frame.
Canvas {
    id: plate

    property color fill: Design.Theme.panelIron
    // Corner cut in pixels; a list of four (top-left, top-right, bottom-right,
    // bottom-left) cuts each corner differently, 0 leaves a square corner.
    property var chamfer: Design.Metrics.chamferMedium
    property bool recessed: false
    property real grain: Design.Theme.grainStrength
    property real bevel: 0.38
    property bool outlined: Design.Theme.highContrast
    property bool rivets: false
    property real rivetInset: Design.Metrics.space8
    // Optional painted edge (selection, a nation's mark) drawn just inside the bevel.
    property color edge: "transparent"
    property real edgeWidth: 0
    property real fillOpacity: 1

    readonly property string grainSource: Design.Theme.grainTexture

    function corners() {
        var c = plate.chamfer;
        var list = (typeof c === "number") ? [c, c, c, c] : (c && c.length === 4 ? c : [0, 0, 0, 0]);
        var limit = Math.max(0, Math.min(width, height) / 2 - 1);
        return list.map(function (v) {
                return Math.max(0, Math.min(limit, Number(v) || 0));
            });
    }

    function tracePath(ctx, inset, k) {
        var w = width, h = height, i = inset;
        ctx.beginPath();
        ctx.moveTo(i + k[0], i);
        ctx.lineTo(w - i - k[1], i);
        if (k[1] > 0)
            ctx.lineTo(w - i, i + k[1]);
        ctx.lineTo(w - i, h - i - k[2]);
        if (k[2] > 0)
            ctx.lineTo(w - i - k[2], h - i);
        ctx.lineTo(i + k[3], h - i);
        if (k[3] > 0)
            ctx.lineTo(i, h - i - k[3]);
        ctx.lineTo(i, i + k[0]);
        if (k[0] > 0)
            ctx.lineTo(i + k[0], i);
        ctx.closePath();
    }

    // The upper lip (top edge and both upper cuts) and the lower lip, as open
    // strokes, so each can take its own light.
    function strokeLip(ctx, inset, k, upper) {
        var w = width, h = height, i = inset;
        ctx.beginPath();
        if (upper) {
            ctx.moveTo(i, h - i - k[3] - 1);
            ctx.lineTo(i, i + k[0]);
            ctx.lineTo(i + k[0], i);
            ctx.lineTo(w - i - k[1], i);
            ctx.lineTo(w - i, i + k[1]);
        } else {
            ctx.moveTo(w - i, i + k[1] + 1);
            ctx.lineTo(w - i, h - i - k[2]);
            ctx.lineTo(w - i - k[2], h - i);
            ctx.lineTo(i + k[3], h - i);
            ctx.lineTo(i, h - i - k[3]);
        }
        ctx.stroke();
    }

    renderStrategy: Canvas.Immediate
    Accessible.ignored: true

    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onFillChanged: requestPaint()
    onChamferChanged: requestPaint()
    onRecessedChanged: requestPaint()
    onEdgeChanged: requestPaint()
    onEdgeWidthChanged: requestPaint()
    onBevelChanged: requestPaint()
    onOutlinedChanged: requestPaint()
    onRivetsChanged: requestPaint()
    onRivetInsetChanged: requestPaint()
    onGrainChanged: requestPaint()
    onFillOpacityChanged: requestPaint()
    onImageLoaded: requestPaint()
    // A plate made while its panel was hidden has nothing painted yet.
    onVisibleChanged: requestPaint()
    Component.onCompleted: {
        if (grainSource.length > 0)
            loadImage(grainSource);
    }

    onPaint: {
        var ctx = getContext("2d");
        ctx.reset();
        if (width < 2 || height < 2)
            return;
        var k = corners();
        var hc = Design.Theme.highContrast;
        var top = plate.recessed ? Qt.darker(plate.fill, 1.12) : Qt.lighter(plate.fill, hc ? 1.0 : 1.07);
        var bottom = plate.recessed ? Qt.lighter(plate.fill, 1.06) : Qt.darker(plate.fill, hc ? 1.0 : 1.22);
        ctx.globalAlpha = plate.fillOpacity;
        tracePath(ctx, 0, k);
        var face = ctx.createLinearGradient(0, 0, 0, height);
        face.addColorStop(0, top);
        face.addColorStop(Math.min(0.5, 40 / height), plate.fill);
        face.addColorStop(1, bottom);
        ctx.fillStyle = face;
        ctx.fill();
        if (!hc && plate.grain > 0 && plate.grainSource.length > 0 && isImageLoaded(plate.grainSource)) {
            ctx.save();
            tracePath(ctx, 0, k);
            ctx.clip();
            ctx.globalAlpha = plate.grain * plate.fillOpacity;
            ctx.fillStyle = ctx.createPattern(plate.grainSource, "repeat");
            ctx.fillRect(0, 0, width, height);
            ctx.restore();
        }
        ctx.globalAlpha = 1;
        if (plate.edgeWidth > 0 && plate.edge.a > 0) {
            ctx.lineWidth = plate.edgeWidth;
            ctx.strokeStyle = plate.edge;
            tracePath(ctx, plate.edgeWidth / 2 + 1, k);
            ctx.stroke();
        }
        if (plate.bevel > 0 && !hc) {
            var light = Qt.rgba(1, 0.93, 0.80, (plate.recessed ? 0.10 : 0.20) * plate.bevel);
            var dark = Qt.rgba(0, 0, 0, (plate.recessed ? 0.70 : 0.55) * plate.bevel);
            ctx.lineWidth = 1;
            ctx.strokeStyle = plate.recessed ? dark : light;
            strokeLip(ctx, 1.5, k, true);
            ctx.strokeStyle = plate.recessed ? light : dark;
            strokeLip(ctx, 1.5, k, false);
            if (plate.recessed) {
                // A second, softer shadow line: the well has depth, not a groove.
                ctx.strokeStyle = Qt.rgba(0, 0, 0, 0.32 * plate.bevel);
                strokeLip(ctx, 2.5, k, true);
            }
        }
        if (plate.outlined) {
            ctx.lineWidth = 1;
            ctx.strokeStyle = hc ? Design.Theme.borderStrong : Qt.rgba(0, 0, 0, 0.78);
            tracePath(ctx, 0.5, k);
            ctx.stroke();
        }
        if (plate.rivets && !hc) {
            var r = Math.max(2, Design.A11y.scaled(3));
            var inset = plate.rivetInset + r;
            var spots = [[inset + k[0] * 0.3, inset + k[0] * 0.3], [width - inset - k[1] * 0.3, inset + k[1] * 0.3], [width - inset - k[2] * 0.3, height - inset - k[2] * 0.3], [inset + k[3] * 0.3, height - inset - k[3] * 0.3]];
            for (var s = 0; s < spots.length; ++s) {
                var x = spots[s][0], y = spots[s][1];
                ctx.beginPath();
                ctx.arc(x + 0.6, y + 0.9, r + 0.6, 0, Math.PI * 2);
                ctx.fillStyle = Qt.rgba(0, 0, 0, 0.6);
                ctx.fill();
                var dome = ctx.createRadialGradient(x - r * 0.35, y - r * 0.4, 0.2, x, y, r);
                dome.addColorStop(0, Qt.lighter(plate.fill, 2.6));
                dome.addColorStop(0.45, Qt.lighter(plate.fill, 1.12));
                dome.addColorStop(1, Qt.darker(plate.fill, 1.6));
                ctx.beginPath();
                ctx.arc(x, y, r, 0, Math.PI * 2);
                ctx.fillStyle = dome;
                ctx.fill();
            }
        }
    }
}
