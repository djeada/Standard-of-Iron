import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

FocusScope {
    id: story

    required property bool won
    required property bool waiting
    required property bool sonAlive
    property int page: 0
    property bool finished: false
    readonly property bool pending: won && !finished
    readonly property bool still: Design.A11y.reducedMotion
    readonly property string title: [qsTr("Under the altar"), qsTr("The first watch"), qsTr("The Roll-Caller"), qsTr("Relief"), qsTr("The living")][page]
    readonly property string account: [qsTr("The shrine splits along an old seam. Fabius draws out a Roman standard wrapped in a legion’s muster roll. The last sheet is iron."), qsTr("Centuries ago, a Roman legion chained the Iron Dragon beneath this valley. They built the Iron Sepulcher over its heart. The iron bears the same order as the stone at Barrow Field. “Hold until relieved.”"), qsTr("Rome sent no relief. The legion’s commander bound his men to the standard beyond death. His signature matches the writing in the Roll-Caller’s book. The first commander is still recruiting his relief."), qsTr("Fabius raises the ancient standard. “First watch, you are relieved.”\n\nThousands of legionaries salute in silence. One rank at a time, they fade."), qsTr("Fabius turns to the survivors.\n“I’ll call the roll myself. This time, you may answer.”") + "\n\n" + (sonAlive ? qsTr("Titus answers first. “Present, sir.”") : qsTr("From the ranks, a living voice answers. “Present, sir.”"))][page]

    function advance() {
        if (page === 4)
            finished = true;
        else
            ++page;
    }

    objectName: "watchEpilogue"
    visible: pending && !waiting
    focus: visible
    onWonChanged: {
        if (!won) {
            page = 0;
            finished = false;
        }
    }
    onVisibleChanged: {
        if (visible) {
            forceActiveFocus();
            ranks.requestPaint();
        }
    }
    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space || event.key === Qt.Key_Right) {
            if (!event.isAutoRepeat)
                story.advance();
            event.accepted = true;
        } else if (event.key === Qt.Key_Escape) {
            story.finished = true;
            event.accepted = true;
        }
    }

    Rectangle {
        anchors.fill: parent

        gradient: Gradient {
            GradientStop {
                position: 0
                color: "#09141b"
            }

            GradientStop {
                position: 0.39
                color: story.page === 4 ? "#b97746" : "#274649"
            }

            GradientStop {
                position: 0.62
                color: "#111e22"
            }

            GradientStop {
                position: 1
                color: "#080f14"
            }
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: function (wheel) {
                wheel.accepted = true;
            }
        }
    }

    Item {
        id: scene

        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(1200, parent.width)
        height: Math.max(0, copy.y - 20)
        clip: true

        // Two still poses keep the distant ranks cheap to draw. The near
        // shields and saluting arms become distinct as the ranks approach.
        Canvas {
            id: ranks

            anchors.fill: parent
            readonly property bool salute: story.page >= 3
            onSaluteChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            opacity: story.page === 2 || story.page === 3 ? 1 : 0

            Behavior on opacity  {
                NumberAnimation {
                    duration: story.still ? 0 : 650
                }
            }

            onPaint: {
                var ctx = getContext("2d");
                ctx.reset();
                if (width < 2 || height < 2)
                    return;
                for (var row = 0; row < 32; ++row) {
                    var depth = row / 31;
                    var size = height * (0.009 + 0.104 * depth * depth);
                    var y = height * (0.35 + 0.63 * depth * depth);
                    var step = Math.max(width / 138, size * 0.72);
                    ctx.globalAlpha = 0.17 + depth * 0.55;
                    for (var side = -1; side <= 1; side += 2) {
                        var gap = width * (0.07 + depth * 0.09);
                        for (var col = gap + row % 2 * step / 2; col < width / 2; col += step) {
                            ctx.save();
                            ctx.translate(width / 2 + side * col, y);
                            ctx.scale(-side * size, size);
                            ctx.fillStyle = "#b0eae0";
                            ctx.fillRect(-0.15, -1.02, 0.3, 0.27);
                            ctx.fillRect(-0.19, -0.75, 0.38, 0.68);
                            ctx.fillRect(-0.29, -1.43, 0.034, 1.43);
                            ctx.fillStyle = "#234344";
                            ctx.fillRect(-0.25, -0.67, 0.34, 0.56);
                            ctx.fillRect(0.01, -0.94, 0.15, 0.05);
                            ctx.fillStyle = "#dbfff5";
                            ctx.fillRect(-0.28, -0.69, 0.39, 0.04);
                            ctx.fillRect(-0.18, -0.98, 0.39, 0.035);
                            ctx.translate(0.15, -0.68);
                            ctx.rotate(salute ? -0.92 : 1.48);
                            ctx.fillRect(0, 0, 0.48, 0.07);
                            ctx.restore();
                        }
                    }
                }
            }
        }

        // The salute passes into mist from the back rank to the front.
        Rectangle {
            anchors.fill: parent
            visible: story.page === 3

            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: "#09141b"
                }

                GradientStop {
                    position: 0.9
                    color: "#274649"
                }

                GradientStop {
                    position: 1
                    color: "#00274649"
                }
            }

            transform: Translate {
                y: story.page === 3 && !story.still ? scene.height * 0.14 : -scene.height

                Behavior on y  {
                    SequentialAnimation {
                        PauseAnimation {
                            duration: story.page === 3 ? 1550 : 0
                        }

                        NumberAnimation {
                            duration: story.page === 3 ? 2800 : 0
                        }
                    }
                }
            }
        }

        Design.IronStandard {
            anchors.horizontalCenter: parent.horizontalCenter
            height: Math.min(206, scene.height * 0.60)
            width: height * 0.8
            y: scene.height * (story.page >= 3 ? 0.08 : 0.21)
            cloth: "#9d3e2d"
            device: "#e5bf74"

            Behavior on y  {
                NumberAnimation {
                    duration: story.still ? 0 : 830
                    easing.type: Easing.OutCubic
                }
            }
        }

        Rectangle {
            width: Math.min(parent.width * 0.9, inscription.implicitWidth + 58)
            height: inscription.implicitHeight + 20
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            color: "#202b2e"
            border.color: "#998c6b"
            visible: story.page <= 2

            Text {
                id: inscription

                anchors.centerIn: parent
                text: qsTr("HOLD UNTIL RELIEVED")
                font.family: Design.Typography.displayFamily
                font.pixelSize: Design.Typography.caption
                font.letterSpacing: 2
                color: "#ecd4a0"
            }
        }

        Repeater {
            model: 2

            delegate: Rectangle {
                required property int index

                width: scene.width / 2
                height: scene.height
                color: "#1d292d"
                border.color: "#80785f"
                visible: !story.still && story.page === 0
                x: index * width + (index ? 1 : -1) * width * opening
                property real opening: 0

                NumberAnimation on opening  {
                    running: story.visible && !story.still && story.page === 0
                    from: 0
                    to: 1
                    duration: 1350
                    easing.type: Easing.InOutCubic
                }
            }
        }
    }

    Column {
        id: copy

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: controls.top
        anchors.bottomMargin: Math.max(12, story.height * 0.045)
        width: Math.min(story.width - 44, Design.A11y.scaled(620))
        spacing: 12

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: story.title + "    ·    " + (story.page + 1) + " / 5"
            color: "#ebcb87"
            font.family: Design.Typography.displayFamily
            font.pixelSize: Design.Typography.heading
        }

        Text {
            width: parent.width
            text: story.account
            color: Design.Theme.limewash
            font.family: Design.Typography.family
            font.pixelSize: Design.Typography.body
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            lineHeight: 1.2
        }
    }

    Row {
        id: controls

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.max(12, story.height * 0.06)
        spacing: 16

        Design.IronButton {
            visible: story.page < 4
            text: qsTr("Skip")
            onClicked: story.finished = true
        }

        Design.IronButton {
            tone: "primary"
            text: story.page < 4 ? qsTr("Continue") : qsTr("Battle report")
            onClicked: story.advance()
        }
    }
}
