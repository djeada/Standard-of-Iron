import QtQuick 2.15
import ".." as Design

// Paint runs mostly dry towards the free end. Keep the bristle lengths in
// screen pixels so a wide list entry and a short order share the same edge.
Canvas {
    id: root

    property color color: Design.Theme.pigment
    property bool taper: false

    Accessible.ignored: true
    transform: Scale {
        origin.x: root.width / 2
        xScale: Design.Icons.mirrored ? -1 : 1
    }
    onColorChanged: requestPaint()
    onTaperChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onPaint: {
        const c = getContext("2d");
        c.reset();
        const w = width, h = height;
        if (w < 2 || h < 2)
            return;
        if (Design.Theme.highContrast) {
            c.fillStyle = root.color;
            c.fillRect(0, 0, w, h);
            return;
        }
        const length = Math.min(w * 0.11, h * 0.30, 18);
        const pigment = c.createLinearGradient(0, 0, w, 0);
        pigment.addColorStop(0, Qt.lighter(root.color, 1.10));
        pigment.addColorStop(0.33, root.color);
        pigment.addColorStop(0.74, root.taper ? Qt.alpha(root.color, 0.72 * root.color.a) : root.color);
        pigment.addColorStop(1, root.taper ? Qt.alpha(root.color, 0) : Qt.darker(root.color, 1.18));

        // Slender, uneven fibres. Sampling in pairs leaves a visible dry
        // streak at the end of each pass even on the smallest buttons.
        const ends = [0.78, 0.46, 0.64, 0.22, 0.29, 0.35, 0.21, 0.3, 0.34, 0.25, 0.57, 0.18, 0.24, 0.31, 0.47, 0.38, 0.66, 0.42, 0.28, 0.32, 0.23, 0.36, 0.19, 0.44, 0.67, 0.35, 0.73];
        const dy = (h - 3) / ends.length;
        c.fillStyle = pigment;
        c.beginPath();
        c.moveTo(length * 0.3, 2);
        c.lineTo(w * 0.23, 1);
        c.lineTo(w * 0.77, 1.5);
        for (let i = 0; i < ends.length; ++i) {
            const x = w - ends[i] * length;
            c.lineTo(x, 1 + i * dy);
            c.lineTo(x - 0.5, 1 + (i + 1) * dy);
        }
        c.lineTo(w * 0.46, h - 1);
        c.lineTo(length * 0.4, h - 1.5);
        for (let j = ends.length - 1; j >= 0; --j) {
            const start = length * 0.52 * ends[(j * 7) % ends.length];
            c.lineTo(start, 2 + (j + 1) * dy);
            c.lineTo(start + 0.75, 2 + j * dy);
        }
        c.closePath();
        c.fill();
        c.fillStyle = Qt.alpha(Design.Theme.limewash, 0.15 * root.color.a);
        c.fillRect(length * 0.65, 3, w * 0.33, 0.8);
        c.fillRect(w * 0.60, h - 4, w * 0.24, 0.7);
        c.fillStyle = Qt.alpha(root.color, 0.54 * root.color.a);
        c.fillRect(w * 0.04, h - 1, w * 0.30, 1);
        c.fillRect(w * 0.10, 0, w * 0.50, 1);
    }
}
