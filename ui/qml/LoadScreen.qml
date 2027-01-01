import QtQuick 2.15
import QtQuick.Controls 2.15
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

Rectangle {
    id: load_screen

    property real progress: 0
    // The engine reports fractions as floats. Round stage boundaries like 0.90,
    // but reserve 100% for the engine's completion signal.
    readonly property int display_percent: progress >= 1 ? 100 : Math.min(99, Math.max(0, Math.round(progress * 100)))
    property bool is_loading: false
    property string stage_text: qsTr("Loading...")
    property int bg_index: Math.floor(Math.random() * StyleGuide.backdrops.length)

    property var dispatch: null
    readonly property bool hasDispatch: !!(dispatch && dispatch.title && dispatch.teaching_goal)

    Connections {
        target: typeof game !== "undefined" && game ? game.setup : null
        ignoreUnknownSignals: true
        function onCurrent_mission_changed() {
            if (load_screen.is_loading && game.setup.current_mission_objectives) {
                load_screen.dispatch = game.setup.current_mission_objectives();
                tip_plate.draw_tip();
            }
        }
    }

    anchors.fill: parent
    clip: true
    color: Design.Theme.night
    visible: is_loading

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onWheel: function (wheel) {
            wheel.accepted = true;
        }
    }
    onIs_loadingChanged: {
        if (is_loading) {
            bg_index = (bg_index + 1) % StyleGuide.backdrops.length;
            tip_plate.draw_tip();
        } else {
            dispatch = null;
        }
    }

    Image {
        anchors.fill: parent
        visible: !Design.Theme.highContrast
        source: StyleGuide.backdrops[load_screen.bg_index]
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
    }

    Design.IronWall {
        anchors.horizontalCenter: parent.horizontalCenter
        width: loading_content.width + 2 * Design.Metrics.space32
        height: parent.height - y
        y: loading_content.y - Design.Metrics.space24
    }

    Column {
        id: loading_content

        objectName: "loading_content"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: tip_plate.top
        anchors.bottomMargin: Design.Metrics.space16
        spacing: Design.Metrics.space12
        width: tip_plate.width

        Design.IronHeading {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(implicitWidth, parent.width)
            text: load_screen.hasDispatch ? load_screen.dispatch.title : qsTr("Loading...")
            pixelSize: load_screen.height < 500 ? Design.Typography.heading : Design.Typography.title
        }

        Design.IronProgressBar {
            objectName: "loading_progress_bar"
            width: parent.width
            height: Design.Metrics.space8
            animateChanges: false
            value: load_screen.display_percent / 100
        }

        Item {
            width: parent.width
            height: Math.max(stage_label.implicitHeight, percentage.implicitHeight)

            Text {
                id: stage_label

                anchors.left: parent.left
                anchors.right: percentage.left
                anchors.rightMargin: Design.Metrics.space16
                text: load_screen.stage_text
                color: Design.Theme.ink
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                elide: Text.ElideRight
            }

            Text {
                id: percentage

                objectName: "loading_percentage"
                anchors.right: parent.right
                text: qsTr("%1%").arg(load_screen.display_percent)
                color: Design.Theme.ink
                font.family: Design.Typography.family
                font.pixelSize: Design.Typography.label
                font.weight: Design.Typography.bold
            }
        }
    }

    Item {
        id: tip_plate
        objectName: "tip_plate"

        function draw_tip() {
            if (load_screen.hasDispatch && load_screen.dispatch.teaching_goal) {
                tip_text.text = load_screen.dispatch.teaching_goal;
                return;
            }
            if (typeof LoadingTips === "undefined")
                return;
            var drawn = LoadingTips.next();
            if (drawn.length > 0)
                tip_text.text = drawn;
        }

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Design.Metrics.space24
        width: Math.min(parent.width * 0.72, 820)
        height: tip_column.implicitHeight
        visible: tip_text.text.length > 0
        opacity: 1

        Component.onCompleted: tip_plate.draw_tip()

        SequentialAnimation {
            id: tip_turn

            NumberAnimation {
                target: tip_plate
                property: "opacity"
                to: 0
                duration: Design.A11y.reducedMotion ? 0 : 420
                easing.type: Easing.InQuad
            }

            ScriptAction {
                script: tip_plate.draw_tip()
            }

            NumberAnimation {
                target: tip_plate
                property: "opacity"
                to: 1
                duration: Design.A11y.reducedMotion ? 0 : 420
                easing.type: Easing.OutQuad
            }
        }

        Timer {
            interval: 7000
            running: load_screen.is_loading && tip_plate.visible && !load_screen.hasDispatch
            repeat: true
            onTriggered: {
                if (!tip_turn.running)
                    tip_turn.start();
            }
        }

        Column {
            id: tip_column

            width: parent.width
            spacing: 10

            Text {
                id: tip_text

                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: ""
                color: Design.Theme.inkMuted
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.body
                font.italic: true
                font.letterSpacing: 0.4
            }
        }
    }
}
