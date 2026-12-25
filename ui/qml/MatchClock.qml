import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The time that is left and the next wave, on a slip, while the wall is not on the screen.
Design.IronPanel {
    id: root

    required property StateBook facts

    objectName: "matchClock"
    accessibleName: lines.text
    implicitWidth: lines.implicitWidth + contentPadding * 2
    implicitHeight: lines.implicitHeight + contentPadding * 2
    contentPadding: Design.Metrics.space8
    paper: true
    still: true
    visible: facts.timed || facts.waves !== null

    Text {
        id: lines

        text: [root.facts.timed ? qsTr("%1 left").arg(root.facts.countdown(root.facts.seconds_left)) : "", root.facts.waves ? root.facts.wave_words + " · " + root.facts.wave_number : ""].filter(line => line !== "").join("\n")
        color: (root.facts.timed && root.facts.seconds_left <= 60) || root.facts.wave_near ? Design.Theme.rubric : Design.Theme.ink
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.body
        font.weight: Design.Typography.bold
    }
}
