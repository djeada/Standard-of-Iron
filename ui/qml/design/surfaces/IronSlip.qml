import QtQuick 2.15
import ".." as Design

// A slip of parchment and the shadow it throws: what a dialog, a menu or a note is on.
Item {
    property alias spread: shadow.spread

    Design.IronShadow {
        id: shadow
    }

    Design.IronParchment {
        anchors.fill: parent
    }
}
