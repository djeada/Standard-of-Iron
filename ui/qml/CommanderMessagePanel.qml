import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Views 1.0

Item {
    id: messageRoot

    property var source: (typeof game !== 'undefined' && game && game.commander_message) ? game.commander_message : null
    readonly property bool showing: source !== null && source.active
    readonly property var faction: Design.FactionTheme.describe(source ? source.nation : "")
    readonly property color accent: faction.accent
    readonly property string speakerType: source ? source.speaker_id : ""
    readonly property string speakerPose: source ? source.pose : ""
    readonly property bool allySpeaker: source !== null && source.relationship === "ally"
    readonly property string relationshipTag: allySpeaker ? qsTr("ALLY") : ""
    readonly property var request: source && source.request ? source.request : ({})
    readonly property bool asking: (request.amount || 0) > 0 && !!request.resource

    property real maxHeight: 0
    property bool compact: false
    readonly property real columnWidth: compact ? Math.max(Design.Metrics.space24 * 12, Math.min(Design.Metrics.space24 * 26, (messageRoot.parent ? messageRoot.parent.width : 0) * 0.34)) : Math.max(Design.Metrics.space24 * 15, Math.min(Design.Metrics.space24 * 20, (messageRoot.parent ? messageRoot.parent.width : 0) * 0.27))
    readonly property real chromeHeight: Design.Metrics.space12 * 2 + Design.Metrics.space24 * (compact ? 2 : 4)
    readonly property real lineRoom: maxHeight > 0 ? Math.max(Design.Typography.caption * 3, maxHeight - chromeHeight) : 100000

    signal requestAnswered(bool accepted)

    property int revealed: 0

    function dismiss() {
        if (messageRoot.source)
            messageRoot.source.dismiss();
    }

    // Once: his buttons stay in sight while the panel fades out.
    function answer_request(accepted) {
        if (!messageRoot.showing)
            return;
        var ask = messageRoot.request;
        if (accepted && typeof game !== 'undefined' && game && game.production && game.production.send_to_ally)
            game.production.send_to_ally(ask.owner_id, ask.resource, ask.amount);
        messageRoot.requestAnswered(accepted);
        messageRoot.dismiss();
    }

    implicitWidth: panel.implicitWidth
    implicitHeight: panel.implicitHeight
    opacity: showing ? 1 : 0

    Behavior on opacity  {
        NumberAnimation {
            duration: Design.Motion.deliberate
            easing.type: Design.Motion.standardEasing
        }
    }

    readonly property string bodyText: messageRoot.source ? messageRoot.source.text : ""

    // He speaks at a speaking pace, not at the pace the text is typed out:
    // the line is on screen long before he has finished saying it.
    property bool speakingLine: false
    readonly property int speechMilliseconds: Math.max(1600, Math.min(9000, bodyText.length * 62))

    // He starts over with every new line, and when he says the same one again.
    function begin_line() {
        messageRoot.revealed = Design.A11y.reducedMotion ? 9999 : 0;
        messageRoot.speakingLine = messageRoot.bodyText.length > 0;
        speechClock.restart();
    }

    onBodyTextChanged: messageRoot.begin_line()
    onShowingChanged: {
        if (messageRoot.showing)
            messageRoot.begin_line();
    }

    Timer {
        id: speechClock

        interval: messageRoot.speechMilliseconds
        onTriggered: messageRoot.speakingLine = false
    }

    Timer {
        id: typewriter

        interval: 22
        repeat: true
        running: messageRoot.showing && !Design.A11y.reducedMotion && messageRoot.revealed < messageRoot.bodyText.length
        onTriggered: messageRoot.revealed += 1
    }

    Text {
        id: lineMetrics

        visible: false
        width: messageRoot.columnWidth
        height: messageRoot.lineRoom
        text: messageRoot.bodyText
        wrapMode: Text.WordWrap
        fontSizeMode: Text.Fit
        minimumPixelSize: Design.Typography.caption
        font.family: Design.Typography.displayFamily
        font.pixelSize: Design.Typography.body
        font.italic: true
        lineHeight: 1.25
    }

    Design.IronPanel {
        id: panel

        // A plate takes every click on it, so a faded one has to go. The rule stands here
        // because the root's own "visible" belongs to whoever puts him on the screen.
        visible: messageRoot.opacity > 0
        raised: true
        still: true
        translucent: true
        implicitWidth: content.implicitWidth + (Design.Metrics.space12 * 2)
        implicitHeight: content.implicitHeight + (Design.Metrics.space12 * 2)

        transform: Translate {
            x: messageRoot.showing ? 0 : Design.Metrics.space32

            Behavior on x  {
                NumberAnimation {
                    duration: Design.Motion.deliberate
                    easing.type: Design.Motion.emphasizedEasing
                }
            }
        }

        RowLayout {
            id: content

            anchors.fill: parent
            spacing: Design.Metrics.space12

            Item {
                Layout.alignment: Qt.AlignTop
                implicitWidth: Design.Metrics.space24 * (messageRoot.compact ? 2.5 : 5.5)
                implicitHeight: Design.Metrics.space24 * (messageRoot.compact ? 3 : 6.5)

                Design.IronPlate {
                    id: portraitFrame

                    anchors.fill: parent
                    fill: Design.Theme.backgroundDeep
                    recessed: true
                    grain: 0
                    chamfer: 0
                    clip: true

                    // The commander himself: the unit the game fields for him,
                    // framed as a bust and talking while his line is spoken.
                    CommanderPortraitView {
                        id: portrait

                        objectName: "commanderPortrait"
                        anchors.fill: parent
                        anchors.margins: Design.Metrics.borderFocus
                        troopType: messageRoot.speakerType
                        nation: messageRoot.source ? messageRoot.source.nation : ""
                        pose: messageRoot.speakerPose
                        speaking: messageRoot.showing
                        talking: messageRoot.showing && messageRoot.speakingLine && !Design.A11y.reducedMotion
                    }

                    // Until the live bust has drawn its first frame, and for a
                    // speaker the game fields no unit for, his painted art holds
                    // the frame so it is never an empty box.
                    Image {
                        id: paintedPortrait

                        objectName: "commanderPaintedPortrait"
                        anchors.fill: parent
                        anchors.margins: Design.Metrics.borderFocus
                        source: portrait.live ? "" : Design.Icons.unit(messageRoot.speakerType, messageRoot.source ? messageRoot.source.nation : "")
                        visible: !portrait.live && status === Image.Ready
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        mipmap: false
                        asynchronous: false
                    }

                    Text {
                        objectName: "commanderPortraitGlyph"
                        anchors.centerIn: parent
                        visible: !portrait.live && !paintedPortrait.visible
                        text: Design.Icons.commander
                        color: messageRoot.accent
                        font.pixelSize: parent.height * 0.5
                    }

                    // Seats the bust in the frame: the corners fall away into
                    // the panel instead of ending on a hard rectangle.
                    Rectangle {
                        anchors.fill: parent
                        visible: portrait.live

                        gradient: Gradient {
                            GradientStop {
                                position: 0.0
                                color: Qt.rgba(0.04, 0.03, 0.03, 0.30)
                            }

                            GradientStop {
                                position: 0.30
                                color: "transparent"
                            }

                            GradientStop {
                                position: 0.72
                                color: "transparent"
                            }

                            GradientStop {
                                position: 1.0
                                color: Qt.rgba(0.04, 0.03, 0.03, 0.62)
                            }
                        }
                    }

                    Rectangle {
                        anchors.fill: parent
                        color: messageRoot.accent
                        opacity: 0.0
                        visible: Design.Motion.allowAmbientLoops

                        SequentialAnimation on opacity  {
                            running: Design.Motion.allowAmbientLoops && panel.visible
                            loops: Animation.Infinite

                            NumberAnimation {
                                to: 0.08
                                duration: 1700
                                easing.type: Easing.InOutSine
                            }

                            NumberAnimation {
                                to: 0.0
                                duration: 2300
                                easing.type: Easing.InOutSine
                            }
                        }
                    }
                }
            }

            ColumnLayout {

                Layout.fillWidth: true
                Layout.preferredWidth: messageRoot.columnWidth
                Layout.maximumWidth: messageRoot.columnWidth
                spacing: Design.Metrics.space4

                Text {
                    Layout.fillWidth: true
                    text: messageRoot.source ? messageRoot.source.speaker_name : ""
                    color: Design.Theme.textPrimary
                    elide: Text.ElideRight
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: Design.Typography.caption
                    font.family: Design.Typography.displayFamily
                    font.pixelSize: messageRoot.compact ? Design.Typography.body : Design.Typography.subheading
                    font.weight: Design.Typography.bold
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: !messageRoot.compact || messageRoot.allySpeaker
                    spacing: Design.Metrics.space8

                    Text {
                        id: allyTag

                        objectName: "commanderAllyTag"
                        visible: messageRoot.allySpeaker
                        text: messageRoot.relationshipTag
                        color: Design.Theme.success
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                        font.weight: Design.Typography.bold
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: messageRoot.faction.name + "  " + messageRoot.faction.glyph
                        color: Design.Theme.textSecondary
                        elide: Text.ElideRight
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.caption
                    }
                }

                Design.IronDivider {
                    Layout.fillWidth: true
                    Layout.topMargin: Design.Metrics.space4
                }

                Text {
                    id: line

                    Layout.fillWidth: true
                    Layout.topMargin: Design.Metrics.space4
                    Layout.preferredHeight: Math.min(lineMetrics.contentHeight, messageRoot.lineRoom)
                    text: messageRoot.compact || Design.A11y.reducedMotion ? messageRoot.bodyText : messageRoot.bodyText.substring(0, messageRoot.revealed)
                    color: Design.Theme.textPrimary
                    wrapMode: Text.WordWrap
                    font.family: Design.Typography.displayFamily
                    font.pixelSize: lineMetrics.fontInfo.pixelSize
                    font.italic: true
                    lineHeight: 1.25
                }

                RowLayout {
                    objectName: "commanderRequestRow"
                    Layout.fillWidth: true
                    Layout.topMargin: Design.Metrics.space4
                    visible: messageRoot.asking
                    spacing: Design.Metrics.space8

                    Item {
                        Layout.fillWidth: true
                    }

                    Design.IronButton {
                        objectName: "commanderRequestDecline"
                        text: qsTr("Decline")
                        onClicked: messageRoot.answer_request(false)
                    }

                    Design.IronButton {
                        objectName: "commanderRequestSend"
                        tone: "primary"
                        text: qsTr("Send %1 %2").arg(messageRoot.request.amount || 0).arg(messageRoot.request.resource_label || "")
                        onClicked: messageRoot.answer_request(true)
                        ToolTip.visible: hovered
                        ToolTip.delay: Design.Metrics.tooltipDelay
                        ToolTip.text: qsTr("Give it from your stores. Sending needs a marketplace.")
                    }
                }

                Text {
                    Layout.fillWidth: true
                    Layout.topMargin: Design.Metrics.space4
                    visible: !messageRoot.asking && !messageRoot.compact
                    text: qsTr("Click to dismiss")
                    color: Design.Theme.textDisabled
                    horizontalAlignment: Text.AlignRight
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.caption
                }
            }
        }

        MouseArea {
            z: -1
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            enabled: messageRoot.showing
            onClicked: messageRoot.dismiss()
        }
    }
}
