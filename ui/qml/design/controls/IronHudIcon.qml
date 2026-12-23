import QtQuick 2.15
import ".." as Design

// Keep the mark independent of its button's hit area and the counter's digits.
Design.IronVectorIcon {
    monochrome: true
    tint: Design.Theme.accent
    Accessible.ignored: true
}
