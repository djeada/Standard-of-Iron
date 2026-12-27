import QtQuick 2.15

// One pull of a wide brush: two dry ends and a middle as long as it has to be.
Item {
    id: root

    property real unit: 1
    readonly property bool brief: width < 640 * unit
    readonly property real dry_end: Math.min(width / 2, 60 * unit)

    component Pull: Image {
        height: root.height
        source: root.brief ? "qrc:/assets/ui/brush_line_short.png" : "qrc:/assets/ui/brush_line.png"
        mipmap: true
        smooth: true
    }

    Pull {
        width: root.dry_end
        sourceClipRect: Qt.rect(0, 0, 120, 72)
    }
    Pull {
        x: root.dry_end
        width: root.width - 2 * root.dry_end
        sourceClipRect: Qt.rect(120, 0, root.brief ? 600 : 2560, 72)
    }
    Pull {
        x: root.width - root.dry_end
        width: root.dry_end
        sourceClipRect: Qt.rect(root.brief ? 720 : 2680, 0, 120, 72)
    }
}
