import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import StandardOfIron.Design 1.0 as Design

Item {
    id: root

    property var tutorial: (typeof game !== 'undefined' && game && game.tutorial) ? game.tutorial : null
    property bool game_is_paused: false

    property int max_height: 10000

    readonly property bool active: tutorial !== null && tutorial.active
    readonly property bool collapsed: tutorial !== null && !tutorial.visible
    readonly property bool compactHeight: max_height < Design.A11y.scaled(460)
    readonly property int panelWidth: Math.min(Design.Metrics.space24 * 17, Math.max(Design.Metrics.space24 * 12, parent ? parent.width * 0.3 : 360))

    signal pause_requested
    signal help_requested

    readonly property bool can_show_target: tutorial !== null && tutorial.has_focus_point

    function look_at_focus() {
        if (!root.can_show_target || typeof game === 'undefined' || !game.camera || !game.camera.look_at_world)
            return;
        var points = root.tutorial.focus_points;
        if (!points || points.length === 0)
            return;
        var lead_x = points[0].world_x || 0;
        var lead_z = points[0].world_z || 0;
        var sum_x = 0;
        var sum_z = 0;
        var count = 0;
        for (var i = 0; i < points.length; ++i) {
            var dx = (points[i].world_x || 0) - lead_x;
            var dz = (points[i].world_z || 0) - lead_z;
            if (dx * dx + dz * dz > root.focus_cluster_radius * root.focus_cluster_radius)
                continue;
            sum_x += points[i].world_x || 0;
            sum_z += points[i].world_z || 0;
            ++count;
        }
        game.camera.look_at_world(sum_x / count, sum_z / count);
    }

    readonly property real focus_cluster_radius: 30
    readonly property int skip_arm_delay_ms: 1200
    property double skip_armed_at: 0
    property bool confirming_end: false
    readonly property string skip_arm_key: tutorial ? (tutorial.step_index + ":" + tutorial.step_complete) : ""
    onSkip_arm_keyChanged: {
        root.confirming_end = false;
        root.skip_armed_at = Date.now() + root.skip_arm_delay_ms;
        Qt.callLater(function () {
                if (!root.tutorial)
                    return;
                if (root.tutorial.step_complete && cardScroller.contentHeight > cardScroller.height)
                    cardScroller.contentY = cardScroller.contentHeight - cardScroller.height;
                else if (!root.tutorial.step_complete)
                    cardScroller.contentY = 0;
            });
    }

    function request_skip() {
        if (!root.tutorial || Date.now() < root.skip_armed_at)
            return;
        root.tutorial.skip_step();
    }

    visible: active
    implicitWidth: panelWidth
    // Keep the action row anchored while a compact card scrolls from the
    // objective to the completion note.
    implicitHeight: collapsed ? collapsedBar.implicitHeight : compactHeight ? max_height : Math.min(card.implicitHeight, max_height)
    width: implicitWidth
    height: implicitHeight

    Accessible.role: Accessible.Pane
    Accessible.name: qsTr("Tutorial")

    Design.IronPanel {
        id: collapsedBar

        anchors.left: parent.left
        anchors.right: parent.right
        visible: root.collapsed
        raised: true
        paper: true
        implicitHeight: collapsedRow.implicitHeight + Design.Metrics.space12 * 2

        RowLayout {
            id: collapsedRow

            anchors.fill: parent
            spacing: Design.Metrics.space8

            Text {
                text: Design.Icons.objective
                color: Design.Theme.rubric
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.body
            }

            Text {
                Layout.fillWidth: true
                text: root.tutorial ? qsTr("Tutorial %1/%2: %3").arg(root.tutorial.step_index + 1).arg(root.tutorial.step_count).arg(root.tutorial.title) : ""
                color: Design.Theme.ink
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                elide: Text.ElideRight
            }

            Design.IronButton {

                paper: true
                text: qsTr("Show")
                tone: "primary"
                implicitWidth: Math.max(72, contentItem.implicitWidth + Design.Metrics.space16)
                onClicked: root.tutorial.set_visible(true)
            }
        }
    }

    Design.IronPanel {
        id: card

        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        visible: !root.collapsed
        raised: true
        paper: true
        contentPadding: root.compactHeight ? Design.Metrics.space12 : Design.Metrics.space16
        implicitHeight: column.implicitHeight + (root.compactHeight ? Design.Metrics.space4 : Design.Metrics.space8) + actions.implicitHeight + card.contentPadding * 2
        accessibleName: qsTr("Tutorial step")

        Flickable {
            id: cardScroller

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: actions.top
            anchors.bottomMargin: root.compactHeight ? Design.Metrics.space4 : Design.Metrics.space8
            contentWidth: width
            contentHeight: column.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height

            ScrollBar.vertical: Design.IronScrollBar {
                policy: cardScroller.contentHeight > cardScroller.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
            }

            ColumnLayout {
                id: column

                width: cardScroller.width - (cardScroller.contentHeight > cardScroller.height ? Design.Metrics.space8 : 0)
                spacing: root.compactHeight ? Design.Metrics.space4 : Design.Metrics.space8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: Design.Metrics.space8

                    Text {
                        text: Design.Icons.objective
                        color: Design.Theme.rubric
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.body
                    }

                    Text {
                        Layout.fillWidth: true
                        text: root.tutorial ? qsTr("Step %1 of %2").arg(root.tutorial.step_index + 1).arg(root.tutorial.step_count) : ""
                        color: Design.Theme.inkMuted
                        font.family: Design.Typography.family
                        font.pixelSize: Design.Typography.label
                        elide: Text.ElideRight
                    }

                    Design.IronIconButton {

                        paper: true
                        iconText: "?"
                        tooltip: qsTr("Open the help screen")
                        implicitHeight: Design.Metrics.toolControlHeight
                        onClicked: root.help_requested()
                    }

                    Design.IronIconButton {

                        paper: true
                        iconText: Design.Icons.disclosureOpen
                        tooltip: qsTr("Hide the tutorial card (it can be shown again)")
                        implicitHeight: Design.Metrics.toolControlHeight
                        onClicked: root.tutorial.set_visible(false)
                    }
                }

                Design.IronProgressBar {

                    paper: true
                    Layout.fillWidth: true
                    value: root.tutorial ? (root.tutorial.step_index + (root.tutorial.step_complete ? 1 : 0)) / Math.max(1, root.tutorial.step_count) : 0
                    fillColor: Design.Theme.rubric
                }

                Text {
                    Layout.fillWidth: true
                    text: root.tutorial ? root.tutorial.title : ""
                    color: Design.Theme.ink
                    font.family: Design.Typography.displayFamily
                    font.pixelSize: root.compactHeight ? Design.Typography.subheading : Design.Typography.heading
                    font.weight: Design.Typography.bold
                    wrapMode: Text.WordWrap
                }

                Text {
                    Layout.fillWidth: true
                    text: root.tutorial ? root.tutorial.body : ""
                    color: Design.Theme.inkMuted
                    font.family: Design.Typography.family
                    font.pixelSize: root.compactHeight ? Design.Typography.label : Design.Typography.body
                    wrapMode: Text.WordWrap
                }

                Design.IronObjectiveRow {

                    paper: true
                    Layout.fillWidth: true
                    objectiveText: root.tutorial ? root.tutorial.objective : ""
                    objectiveState: root.tutorial ? root.tutorial.objective_state : "active"
                    detail: root.tutorial ? root.tutorial.progress_text : ""
                    progress: root.tutorial ? root.tutorial.progress : -1
                }

                Item {
                    Layout.fillWidth: true
                    visible: root.tutorial && root.tutorial.hint !== "" && !root.tutorial.step_complete
                    implicitHeight: hintRow.implicitHeight + Design.Metrics.space8

                    RowLayout {
                        id: hintRow

                        anchors.fill: parent
                        spacing: Design.Metrics.space8

                        Text {
                            Layout.alignment: Qt.AlignTop
                            text: Design.Icons.warning
                            color: Design.Theme.rubric
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.body
                        }

                        Text {
                            Layout.fillWidth: true
                            text: root.tutorial ? root.tutorial.hint : ""
                            color: Design.Theme.ink
                            font.family: Design.Typography.family
                            font.pixelSize: Design.Typography.label
                            wrapMode: Text.WordWrap
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: root.tutorial && root.tutorial.step_complete
                    text: root.tutorial && root.tutorial.completion_note ? root.tutorial.completion_note : root.tutorial && root.tutorial.step_index + 1 >= root.tutorial.step_count ? qsTr("Well done - the tutorial is complete.") : qsTr("Well done. The next step follows in a moment, or press Continue.")
                    color: Design.Theme.ink
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.label
                    font.weight: Design.Typography.medium
                    wrapMode: Text.WordWrap
                }
            }
        }

        Flow {
            id: actions

            readonly property real stepButtonWidth: Math.max(88, Math.max(skipButton.contentItem.implicitWidth, continueButton.contentItem.implicitWidth) + Design.Metrics.space16)

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            spacing: Design.Metrics.space8

            Design.IronButton {

                paper: true
                text: root.game_is_paused ? qsTr("Resume") : qsTr("Pause")
                tone: root.game_is_paused ? "primary" : "secondary"
                visible: !root.confirming_end
                implicitWidth: Math.max(88, contentItem.implicitWidth + Design.Metrics.space16)
                onClicked: root.pause_requested()
            }

            Design.IronButton {

                paper: true
                objectName: "tutorialShowMeButton"
                text: qsTr("Show me")
                tone: "secondary"
                visible: !root.confirming_end
                implicitWidth: Math.max(88, contentItem.implicitWidth + Design.Metrics.space16)
                enabled: root.can_show_target && !root.tutorial.step_complete
                onClicked: root.look_at_focus()
            }

            Design.IronButton {

                paper: true
                text: qsTr("Replay step")
                visible: !root.confirming_end
                implicitWidth: Math.max(88, contentItem.implicitWidth + Design.Metrics.space16)
                onClicked: root.tutorial.replay_step()
            }

            Design.IronButton {

                paper: true
                id: skipButton

                objectName: "tutorialSkipButton"
                text: qsTr("Skip step")
                implicitWidth: actions.stepButtonWidth
                visible: !root.confirming_end && root.tutorial && !root.tutorial.step_complete
                onClicked: root.request_skip()
            }

            Design.IronButton {

                paper: true
                id: continueButton

                objectName: "tutorialContinueButton"
                text: qsTr("Continue")
                tone: "primary"
                implicitWidth: actions.stepButtonWidth
                visible: !root.confirming_end && root.tutorial && root.tutorial.step_complete
                onClicked: root.tutorial.continue_step()
            }

            Design.IronButton {

                paper: true
                text: qsTr("Keep tutorial")
                tone: "secondary"
                visible: root.confirming_end
                implicitWidth: Math.max(104, contentItem.implicitWidth + Design.Metrics.space16)
                onClicked: root.confirming_end = false
            }

            Design.IronButton {

                paper: true
                objectName: "tutorialEndButton"
                text: root.confirming_end ? qsTr("Confirm end") : qsTr("End tutorial")
                tone: "destructive"
                implicitWidth: Math.max(88, contentItem.implicitWidth + Design.Metrics.space16)
                onClicked: {
                    if (!root.confirming_end) {
                        root.confirming_end = true;
                        return;
                    }
                    root.confirming_end = false;
                    root.tutorial.stop();
                }
            }
        }
    }
}
