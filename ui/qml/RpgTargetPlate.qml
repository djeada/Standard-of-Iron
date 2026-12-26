import QtQuick 2.15
import QtQuick.Layouts 2.15
import StandardOfIron.Design 1.0 as Design

RpgPassing {
    id: targetPlate
    objectName: "rpgTargetPlate"

    required property var hud
    required property bool onChampion
    height: targetColumn.implicitHeight + 2 * hud.scaled(10)
    says: Number(hud.status_value("focus_target_max_hp", 0)) > 0 && width >= hud.scaled(150) && !onChampion ? {
        "id": Number(hud.status_value("focus_target_id", 0)),
        "name": String(hud.status_value("focus_target_name", "")),
        "distance": Number(hud.status_value("focus_distance", 0)),
        "hp": Number(hud.status_value("focus_target_hp", 0)),
        "ratio": Number(hud.status_value("focus_target_hp_ratio", 0)),
        "opening": hud.status_value("focus_target_guard_broken", false) === true ? qsTranslate("RpgFpvOverlay", "GUARD BROKEN") : hud.status_value("focus_target_staggered", false) === true ? qsTranslate("RpgFpvOverlay", "STAGGERED") : ""
    } : null

    RpgPlate {
        anchors.fill: parent
    }

    ColumnLayout {
        id: targetColumn

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: hud.scaled(10)
        spacing: hud.scaled(5)

        RowLayout {
            Layout.fillWidth: true
            spacing: hud.scaled(6)

            Rectangle {
                Layout.alignment: Qt.AlignVCenter
                Layout.preferredWidth: hud.scaled(8)
                Layout.preferredHeight: hud.scaled(8)
                rotation: 45
                radius: 1
                color: hud.lockedOn ? hud.bronzeBright : hud.shade(hud.bone, 0.45)
            }

            Text {
                text: targetPlate.said.distance > 0 ? qsTranslate("RpgFpvOverlay", "%1 m").arg(targetPlate.said.distance.toFixed(1)) : qsTranslate("RpgFpvOverlay", "TARGET")
                color: hud.targetInReach ? hud.bronzeBright : hud.shade(hud.bone, 0.75)
                font.family: Design.Typography.family
                font.pixelSize: hud.fontSize(Design.Typography.caption)
                font.weight: Design.Typography.bold
            }

            Text {
                Layout.fillWidth: true
                text: targetPlate.said.name || ""
                color: hud.shade(hud.bone, 0.95)
                elide: Text.ElideRight
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: Math.round(hud.fontSize(Design.Typography.label) * 0.74)
                horizontalAlignment: Text.AlignRight
                font.family: Design.Typography.titleFamily
                font.pixelSize: hud.fontSize(Design.Typography.label)
                font.letterSpacing: Design.Typography.trackingTitle
                font.capitalization: Font.AllUppercase
                font.hintingPreference: Design.Typography.titleHinting
                font.kerning: true
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: hud.scaled(6)

            RpgMeter {
                objectName: "rpgTargetMeter"

                Layout.fillWidth: true
                Layout.preferredHeight: hud.scaled(12)
                value: targetPlate.said.ratio || 0
                subject: targetPlate.said.id || 0
                trails: true
                fillColor: targetPlate.said.opening ? hud.bronzeBright : hud.shade(hud.bone, 0.78)
                crest: false
            }

            Text {
                text: String(targetPlate.said.hp || 0)
                color: hud.shade(hud.bone, 0.8)
                horizontalAlignment: Text.AlignRight
                font.family: Design.Typography.family
                font.pixelSize: hud.fontSize(Design.Typography.label)
                font.weight: Design.Typography.bold
            }
        }

        Text {
            Layout.fillWidth: true
            text: targetPlate.said.opening || ""
            color: Design.Theme.warning
            elide: Text.ElideRight
            visible: text.length > 0
            font.family: Design.Typography.family
            font.pixelSize: hud.fontSize(Design.Typography.caption)
            font.weight: Design.Typography.bold
        }
    }
}
