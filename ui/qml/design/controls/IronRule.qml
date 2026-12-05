import QtQuick 2.15
import ".." as Design

// A brass rule that is struck hard at the leading edge and runs out to
// nothing: it underlines a heading without boxing in what follows.
Rectangle {
    id: root

    property bool strong: true

    implicitWidth: 120
    implicitHeight: Design.Metrics.borderThin
    Accessible.ignored: true

    gradient: Gradient {
        orientation: Gradient.Horizontal

        GradientStop {
            position: Design.Icons.mirrored ? 1 : 0
            color: root.strong ? Design.Theme.accent : Design.Theme.borderStrong
        }

        GradientStop {
            position: Design.Icons.mirrored ? 0.66 : 0.34
            color: root.strong ? Design.Theme.borderStrong : Design.Theme.borderSubtle
        }

        GradientStop {
            position: Design.Icons.mirrored ? 0 : 1
            color: Design.Theme.highContrast ? Design.Theme.borderStrong : "transparent"
        }
    }
}
