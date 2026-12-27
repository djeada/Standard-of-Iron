import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0
import "settings_values.js" as Values

// Only a user gesture writes a setting. Restoring preferences or switching
// graphics presets can change value without feeding a write back to the game.
RowLayout {
    id: root

    property alias from: slider.from
    property alias to: slider.to
    property alias stepSize: slider.stepSize
    property alias snapMode: slider.snapMode
    property alias value: slider.value
    property alias blocked: slider.blocked
    property alias sliderName: slider.objectName
    readonly property string percentage: Values.percent_text(value * 100)
    property string readout: percentage
    property int valueWidth: Design.A11y.scaled(72)

    signal moved
    signal released

    Layout.fillWidth: true
    spacing: Theme.spacingMedium

    Design.IronSlider {
        id: slider

        Layout.fillWidth: true
        stepSize: 0.05
        snapMode: Slider.SnapAlways
        onMoved: root.moved()
        onPressedChanged: {
            if (!pressed)
                root.released();
        }
    }

    Label {
        text: root.readout
        color: Design.Theme.textPrimary
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.body
        horizontalAlignment: Text.AlignRight
        Layout.preferredWidth: root.valueWidth
    }
}
