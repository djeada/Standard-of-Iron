import QtQuick 2.15
import ".." as Design

// A completed bar holds briefly before its label changes, then a single
// glint crosses the newly gilded plate. All three cues share one clock.
Item {
    id: root

    property string subject: ""
    property bool armed: false
    property real progress: 1
    readonly property bool running: reveal.running
    readonly property bool reduced: Design.Motion.reducedMotion
    readonly property bool showResult: progress >= 0.3
    readonly property real labelOpacity: Math.min(1, Math.abs(progress - 0.3) / 0.15)

    // Read identity and level together from the same frame. Loading a save,
    // a selection change or another HUD refresh must never replay the award.
    function observe(key, upgraded, eligible) {
        if (!key || key !== subject || !upgraded)
            finish();
        else if (armed && visible && !reduced)
            reveal.restart();
        subject = key;
        armed = !!key && eligible && !upgraded;
    }

    function finish() {
        reveal.stop();
        progress = 1;
    }

    onReducedChanged: if (reduced)
        finish()
    onVisibleChanged: if (!visible)
        finish()
    anchors.fill: parent
    z: 8
    Accessible.ignored: true

    NumberAnimation {
        id: reveal

        target: root
        property: "progress"
        from: 0
        to: 1
        duration: Design.Motion.cinematic * 2 + Design.Motion.deliberate
    }

    Item {
        anchors.fill: parent
        visible: root.running
        clip: true
        opacity: Math.min(1, root.progress * 5, (1 - root.progress) * 2)

        Rectangle {
            anchors.fill: parent
            color: "transparent"
            border.color: Design.Theme.accent
            border.width: Design.Metrics.borderFocus
        }

        Rectangle {
            width: parent.width * 0.34
            height: parent.height * 2 + width
            anchors.verticalCenter: parent.verticalCenter
            rotation: Design.Icons.mirrored ? -18 : 18
            x: (Design.Icons.mirrored ? 1 - root.progress : root.progress) * (parent.width + width * 2) - width * 1.5
            opacity: Design.Theme.highContrast ? 0 : 0.24
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop {
                    position: 0
                    color: "transparent"
                }
                GradientStop {
                    position: 0.5
                    color: Design.Theme.focus
                }
                GradientStop {
                    position: 1
                    color: "transparent"
                }
            }
        }
    }
}
