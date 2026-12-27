import QtQuick 2.15
import ".." as Design


// A thin wash of ink that shows where something goes or belongs together: a field to
// write in, a list, a notice. A notice has a painted edge in the colour of what it says.
Rectangle {
    property color edge: "transparent"
    property real edgeWidth: 0

    color: Design.Theme.wash
    border.width: edgeWidth > 0 ? edgeWidth : Design.Theme.highContrast ? 1 : 0
    border.color: edgeWidth > 0 ? edge : Design.Theme.line
    Accessible.ignored: true
}
