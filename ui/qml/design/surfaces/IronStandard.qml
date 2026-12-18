import QtQuick 2.15
import ".." as Design

// A short vexillum with a winged spear. The two halves of the device are
// reflected around the shaft so that its silhouette survives at HUD size.
Canvas {
    id: root

    property color cloth: Design.Theme.orderFill
    property color device: Design.Theme.textPrimary

    implicitHeight: Design.A11y.scaled(64)
    implicitWidth: Math.round(height * 0.8)
    Accessible.ignored: true

    onClothChanged: requestPaint()
    onDeviceChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onPaint: {
        const c = getContext("2d");
        c.reset();
        if (width <= 0 || height <= 0)
            return;
        c.scale(width / 80, height / 100);
        function shape(color, points) {
            c.beginPath();
            c.moveTo(points[0], points[1]);
            for (let i = 2; i < points.length; i += 2)
                c.lineTo(points[i], points[i + 1]);
            c.closePath();
            c.fillStyle = color;
            c.fill();
        }

        // The spear tip and the end caps of the crossbar.
        shape(root.device, [40, 0, 45, 10, 42, 13, 42, 23, 38, 23, 38, 13, 35, 10]);
        shape(root.device, [0, 17, 7, 14, 8, 16, 72, 16, 73, 14, 80, 17, 73, 20, 72, 19, 8, 19, 7, 20]);
        const shade = c.createLinearGradient(9, 0, 71, 0);
        shade.addColorStop(0, Qt.darker(root.cloth, 1.28));
        shade.addColorStop(0.25, Qt.lighter(root.cloth, 1.18));
        shade.addColorStop(0.7, root.cloth);
        shade.addColorStop(1, Qt.darker(root.cloth, 1.4));
        shape(shade, [10, 21, 70, 21, 70, 84, 66, 82, 66, 86, 40, 100, 14, 86, 14, 82, 10, 84]);
        for (let i = 0; i < 2; ++i) {
            c.save();
            if (i) {
                c.translate(80, 0);
                c.scale(-1, 1);
            }
            shape(root.cloth, [13, 15, 23, 15, 23, 25, 13, 25]);
            shape(root.cloth, [31, 15, 37, 15, 37, 25, 31, 25]);
            shape(Qt.alpha(root.device, 0.66), [14, 26, 15.5, 26, 15.5, 77, 40, 90, 40, 92, 14, 78]);
            shape(root.device, [17, 38, 35, 48, 36, 54, 22, 46]);
            shape(root.device, [19, 49, 35, 57, 34, 61, 23, 56]);
            shape(root.device, [22, 60, 33, 64, 30, 68, 25, 66]);
            shape(root.device, [40, 84, 23, 75, 35, 79, 40, 75]);
            c.restore();
        }
        shape(root.device, [40, 29, 46, 44, 42, 42, 42, 67, 40, 73, 38, 67, 38, 42, 34, 44]);
    }
}
