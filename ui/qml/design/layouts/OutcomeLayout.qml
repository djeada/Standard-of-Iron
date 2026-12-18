import QtQuick 2.15
import QtQuick.Layouts 1.15
import ".." as Design

Item {
    id: root

    property string outcome: "victory"
    property string factionId: ""
    property string headline: ""
    property string subtitle: ""

    default property alias detail: detailHost.data
    property string primaryAction: qsTr("Continue")
    property string secondaryAction: ""
    property string retryAction: ""
    property string menuAction: ""
    property string dismissAction: ""

    readonly property bool triumphant: outcome !== "defeat"
    readonly property color tone: outcome === "defeat" ? Design.Theme.danger : outcome === "campaign" ? Design.FactionTheme.accentFor(root.factionId) : Design.Theme.success
    readonly property string crest: outcome === "campaign" ? Design.FactionTheme.glyphFor(root.factionId) : outcome === "defeat" ? Design.Icons.defeated : Design.Icons.objective
    readonly property bool compact: width < Design.A11y.scaled(640)
    readonly property string eyebrow: {
        switch (root.outcome) {
        case "campaign":
            return qsTr("CAMPAIGN DECREE");
        case "training":
            return qsTr("FIELD ASSESSMENT");
        case "spectator":
            return qsTr("BATTLEFIELD VERDICT");
        case "defeat":
            return qsTr("COMMAND REPORT");
        }
        return qsTr("BATTLEFIELD VERDICT");
    }

    signal primaryActivated
    signal secondaryActivated
    signal retryActivated
    signal menuActivated
    signal dismissActivated

    Accessible.role: Accessible.AlertMessage
    Accessible.name: root.headline
    Accessible.description: root.subtitle

    // Leave the field visible behind the report, with the darkest part
    // of the veil behind the letters and actions.
    Rectangle {
        anchors.fill: parent
        color: Design.Theme.backgroundDeep
        opacity: Design.Theme.highContrast ? 1 : 0.56
    }

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop {
                position: 0
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.2)
            }
            GradientStop {
                position: 0.32
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.93)
            }
            GradientStop {
                position: 0.7
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.93)
            }
            GradientStop {
                position: 1
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.24)
            }
        }
    }

    Design.IronPanel {
        id: outcomePanel

        anchors.centerIn: parent
        width: Math.min(parent.width - Design.Metrics.space24 * 2, Design.Metrics.space24 * 32)
        height: content.implicitHeight + Design.Metrics.space24 * 2
        plated: false
        contentPadding: 0

        Column {
            id: content

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: Design.Metrics.space24
            anchors.rightMargin: Design.Metrics.space24
            spacing: root.height < 600 ? Design.Metrics.space8 : Design.Metrics.space16

            Design.IronStandard {
                anchors.horizontalCenter: parent.horizontalCenter
                height: root.height < 600 ? Design.Metrics.space32 : Design.A11y.scaled(76)
                cloth: root.triumphant ? Design.Theme.orderFill : Design.Theme.borderStrong
                visible: root.outcome !== "campaign"
            }

            Text {
                width: parent.width
                text: root.outcome === "campaign" ? root.crest + "  ·  " + root.eyebrow : root.eyebrow
                color: root.tone
                font.family: Design.Typography.titleFamily
                font.capitalization: Font.AllUppercase
                font.pixelSize: Design.Typography.caption
                font.weight: Design.Typography.bold
                font.hintingPreference: Design.Typography.titleHinting
                font.kerning: true
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                width: parent.width
                text: root.headline
                color: Design.Theme.textPrimary
                font.family: Design.Typography.titleFamily
                font.capitalization: Font.AllUppercase
                font.pixelSize: Design.Typography.title
                font.weight: Design.Typography.bold
                font.hintingPreference: Design.Typography.titleHinting
                font.kerning: true
                font.letterSpacing: Design.Typography.trackingTitle
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            Text {
                width: parent.width
                visible: root.subtitle !== ""
                text: root.subtitle
                color: Design.Theme.textSecondary
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.bodyLarge
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
            }

            Item {
                id: detailHost

                width: parent.width
                height: childrenRect.height
                visible: children.length > 0
            }

            GridLayout {
                anchors.horizontalCenter: parent.horizontalCenter
                columns: root.compact ? 1 : 2
                columnSpacing: Design.Metrics.space8
                rowSpacing: Design.Metrics.space8

                Design.IronButton {
                    Layout.preferredWidth: Design.A11y.scaled(176)
                    text: root.primaryAction
                    tone: "primary"
                    onClicked: root.primaryActivated()
                }

                Design.IronButton {
                    Layout.preferredWidth: Design.A11y.scaled(176)
                    visible: root.secondaryAction !== ""
                    text: root.secondaryAction
                    onClicked: root.secondaryActivated()
                }

                Design.IronButton {
                    objectName: "outcomeRetryButton"
                    Layout.preferredWidth: Design.A11y.scaled(176)
                    visible: root.retryAction !== ""
                    text: root.retryAction
                    onClicked: root.retryActivated()
                }

                Design.IronButton {
                    objectName: "outcomeMenuButton"
                    readonly property bool alone_on_row: !root.compact && (1 + (root.secondaryAction !== "" ? 1 : 0) + (root.retryAction !== "" ? 1 : 0)) % 2 === 0
                    Layout.preferredWidth: Design.A11y.scaled(176)
                    Layout.columnSpan: alone_on_row ? 2 : 1
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.menuAction !== ""
                    text: root.menuAction
                    onClicked: root.menuActivated()
                }

                Design.IronButton {
                    objectName: "outcomeDismissButton"
                    Layout.preferredWidth: Design.A11y.scaled(176)
                    Layout.columnSpan: root.compact ? 1 : 2
                    Layout.alignment: Qt.AlignHCenter
                    visible: root.dismissAction !== ""
                    text: root.dismissAction
                    tone: "secondary"
                    onClicked: root.dismissActivated()
                }
            }
        }

        transform: Translate {
            id: panelRise

            y: Design.Metrics.space12
        }

        NumberAnimation {
            target: panelRise
            property: "y"
            running: true
            from: Design.Metrics.space12
            to: 0
            duration: Design.Motion.deliberate
            easing.type: Design.Motion.emphasizedEasing
        }
    }

    opacity: 0
    Component.onCompleted: opacity = 1
    Behavior on opacity  {
        NumberAnimation {
            duration: Design.Motion.deliberate
            easing.type: Design.Motion.emphasizedEasing
        }
    }
}
