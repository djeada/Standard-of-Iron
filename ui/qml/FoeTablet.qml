import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The one great foe on this ground, be it a champion, the dragon or a barracks under
// attack: his name on a stone tablet, and under it his life in red paint. There is no
// other bar for anybody's life in the game.
Item {
    id: tablet

    // The record of app/world/great_foe.h, or null or without a name when there is nobody.
    // `guard` runs from 1 to 0 as his guard gives way and is negative for a foe without
    // one. `joints` are the shares of his life at which he changes.
    property var foe: null
    property real unit: 1

    // Who is on it. He keeps his place until the tablet has gone.
    property var said: ({})
    readonly property bool shown: names_somebody(foe)
    readonly property bool fallen: said.ratio === 0
    readonly property bool guarded: said.guard >= 0
    readonly property string quarry: WallStyle.quarry_of(said.nation || "")
    // How far down it reaches, for whatever stands below it.
    readonly property real reach: shown ? (paint.canvas.height + 14) * unit : 0

    readonly property string verdict: said.building ? qsTr("Razed") : qsTr("Slain")
    // Who he is, or what has come over him.
    readonly property string title: said.phase === 3 ? qsTr("III · Frenzy") : said.phase === 2 ? qsTr("II · Lingering fire") : said.phase === 1 ? qsTr("I · High passes") : said.epithet || ""
    readonly property string warning: said.breath_tenths > 0 ? qsTr("Breath in %1 s · Clear the marked ground!").arg((said.breath_tenths / 10).toFixed(1)) : said.guard_broken ? qsTr("Guard broken") : said.staggered ? qsTr("Staggered") : ""

    function names_somebody(record) {
        return !!record && !!record.name;
    }

    onFoeChanged: {
        if (!names_somebody(foe))
            return;
        const known = said.id === foe.id && said.phase === foe.phase;
        said = foe;
        if (!known)
            introduction.restart();
    }

    Timer {
        id: introduction

        interval: 6000
    }

    implicitWidth: paint.implicitWidth
    implicitHeight: paint.implicitHeight
    opacity: shown ? 1 : 0
    visible: opacity > 0

    Accessible.role: Accessible.ProgressBar
    Accessible.name: (said.name || "") + ", " + (fallen ? verdict : qsTr("%1%").arg(Math.ceil((said.ratio || 0) * 100)))
    Accessible.description: said.epithet || ""

    Behavior on opacity  {
        id: turn

        NumberAnimation {
            duration: turn.targetValue > 0 ? Design.Motion.fast : Design.Motion.normal
        }
    }

    // It is let down from above and drawn up again.
    Item {
        id: stone

        width: parent.width
        height: parent.height
        y: tablet.shown || Design.A11y.reducedMotion ? 0 : -0.7 * height

        Behavior on y  {
            id: hoist

            enabled: !Design.A11y.reducedMotion

            NumberAnimation {
                duration: 260
                easing.type: hoist.targetValue < 0 ? Easing.InCubic : Easing.OutCubic
            }
        }

        Image {
            anchors.fill: parent
            source: WallStyle.tablet("tablet", tablet.quarry)
            mipmap: true
        }

        FlakingPaint {
            id: paint

            objectName: "foeLife"
            life: tablet.said
            quarry: tablet.quarry
            unit: tablet.unit
        }

        // Where he changes, the band is cut through to the stone.
        Repeater {
            model: tablet.said.joints || []

            delegate: Rectangle {
                required property real modelData

                x: Math.round((paint.band.x + paint.band.width * modelData - 1) * tablet.unit)
                y: (paint.band.y - 3) * tablet.unit
                width: Math.max(1, Math.round(2 * tablet.unit))
                height: (paint.band.height + 6) * tablet.unit
                color: "#40261f"
                opacity: 0.75

                Rectangle {
                    x: parent.width
                    width: Math.max(1, Math.round(tablet.unit))
                    height: parent.height
                    color: "#fff0d2"
                    opacity: 0.5
                }
            }
        }

        // Cut into the stone and painted, so its lower edges catch the light.
        Letters {
            objectName: "foeName"
            y: Math.round(40.5 * tablet.unit - height / 2)
            room: 480
            text: tablet.said.name || ""
            color: WallStyle.ink(tablet.said.nation || "")
            style: Text.Raised
            styleColor: Qt.rgba(1, 0.95, 0.84, 0.55)
        }

        // The verdict is written where his life was.
        Letters {
            objectName: "foeVerdict"
            y: Math.round((paint.band.y + paint.band.height / 2) * tablet.unit - height / 2)
            room: 460
            size: 21
            text: tablet.verdict
            color: WallStyle.paint
            style: Text.Outline
            styleColor: "#cfc1a5"
            opacity: tablet.fallen ? 1 : 0
            visible: opacity > 0

            // It waits for the last flakes to fall, and goes at once.
            Behavior on opacity  {
                id: judgement

                SequentialAnimation {
                    PauseAnimation {
                        duration: judgement.targetValue > 0 ? 620 : 0
                    }

                    NumberAnimation {
                        duration: judgement.targetValue > 0 ? Design.Motion.fast : 0
                    }
                }
            }
        }

        // What he is known by hangs over the left end: a man's shield, which breaks with
        // his guard, or the thing itself.
        Item {
            x: 34 * tablet.unit
            y: 52 * tablet.unit

            BreakingShield {
                objectName: "foeGuard"
                visible: tablet.guarded
                y: (below_feet - height) / 2
                unit: 1.12 * tablet.unit
                nation: tablet.said.nation || ""
                strain: visible ? 1 - tablet.said.guard : 0
                broken: tablet.said.guard_broken === true || tablet.fallen
            }

            Miniature {
                objectName: "foePicture"
                visible: !tablet.guarded
                x: -width / 2
                y: (below_feet - height) / 2
                unit: tablet.unit
                room: Qt.size(120, 94)
                nation: tablet.said.nation || ""
                picture: tablet.said.building ? "buildings/" + tablet.said.kind : WallStyle.figure(tablet.said.kind)
            }
        }
    }

    component Letters: Text {
        property real size: 27
        property real room: 1
        readonly property int tall: Design.Typography.painted(size, tablet.unit)
        readonly property real gap: 0.085 * tall

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: gap / 2
        width: room * tablet.unit
        horizontalAlignment: Text.AlignHCenter
        textFormat: Text.PlainText
        font.family: Design.Typography.family
        font.pixelSize: tall
        font.bold: true
        font.capitalization: Font.AllUppercase
        font.letterSpacing: gap
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: Math.max(10, Math.round(0.6 * size * tablet.unit))
        elide: Text.ElideRight
    }

    // What is happening to him, or else who he is.
    Lime {
        id: news

        readonly property string words: tablet.fallen ? "" : tablet.warning || (introduction.running ? tablet.title : "")

        objectName: "foeNews"
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.round(90 * tablet.unit)
        opacity: words !== "" ? 1 : 0
        color: tablet.warning !== "" ? Design.Theme.ochre : Design.Theme.limewash
        font.pixelSize: Design.Typography.painted(tablet.warning !== "" ? 27 : 23, tablet.unit)

        onWordsChanged: {
            if (words !== "")
                text = words;
        }

        Behavior on opacity  {
            NumberAnimation {
                duration: Design.Motion.fast
            }
        }
    }
}
