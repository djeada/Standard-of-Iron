import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// The champion in front of the commander: his name cut large over a long
// gauge of his life, with his balance on a narrow one beneath. A fallen champion
// keeps the bar until his name has been read.
Item {
    id: bar

    property bool present: false
    property int championId: 0
    property string championName: ""
    property string championEpithet: ""
    property real healthRatio: 0
    property real poise: -1
    property bool staggered: false
    property bool guardBroken: false
    property real unit: 1.0
    property int namePixels: 24
    property int captionPixels: 12

    readonly property bool slain: _slain
    readonly property bool open: standing && (staggered || guardBroken)
    readonly property bool standing: present && healthRatio > 0
    readonly property bool shown: standing || _slain

    // What the bar last read of him. The game forgets a dead champion within a
    // second, and forgets a living one the moment he is out of reach.
    property int _shownId: 0
    property bool _stood: false
    property bool _slain: false
    property string _name: ""
    property string _epithet: ""
    property real _health: 0
    property real _poise: -1

    implicitHeight: column.implicitHeight
    opacity: shown ? 1 : 0
    visible: opacity > 0

    function follow() {
        if (standing) {
            farewell.stop();
            _slain = false;
            _stood = true;
            _shownId = championId;
            _name = championName;
            _epithet = championEpithet;
            _poise = poise;
            _health = healthRatio;
        } else if (present && _stood && _shownId === championId) {
            _stood = false;
            _slain = true;
            _health = 0;
            farewell.restart();
        }
    }

    // The fields arrive one by one, so they are read together once all are in.
    onPresentChanged: Qt.callLater(follow)
    onChampionIdChanged: Qt.callLater(follow)
    onChampionNameChanged: Qt.callLater(follow)
    onChampionEpithetChanged: Qt.callLater(follow)
    onHealthRatioChanged: Qt.callLater(follow)
    onPoiseChanged: Qt.callLater(follow)
    Component.onCompleted: follow()

    Behavior on opacity  {
        NumberAnimation {
            duration: Design.Motion.reducedMotion ? 0 : 260
        }
    }

    Timer {
        id: farewell

        interval: 2600
        onTriggered: bar._slain = false
    }

    TextMetrics {
        id: nameMetrics

        text: bar._name
        font.family: Design.Typography.titleFamily
        font.capitalization: Font.AllUppercase
        font.hintingPreference: Design.Typography.titleHinting
        font.kerning: true
        font.pixelSize: bar.namePixels
        font.letterSpacing: Design.Typography.trackingTitle
    }

    // Shade behind the name, so it reads against a bright sky.
    Rectangle {
        objectName: "rpgChampionShade"

        anchors.centerIn: column
        width: column.width + Math.round(160 * bar.unit)
        height: column.height + Math.round(26 * bar.unit)
        gradient: Gradient {
            orientation: Gradient.Horizontal

            GradientStop {
                position: 0
                color: Qt.alpha(Design.Theme.backgroundDeep, 0)
            }

            GradientStop {
                position: 0.28
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.58)
            }

            GradientStop {
                position: 0.72
                color: Qt.alpha(Design.Theme.backgroundDeep, 0.58)
            }

            GradientStop {
                position: 1
                color: Qt.alpha(Design.Theme.backgroundDeep, 0)
            }
        }
    }

    Column {
        id: column

        width: parent.width
        spacing: Math.round(4 * bar.unit)

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Math.round(14 * bar.unit)

            Design.IronHedera {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.round(18 * bar.unit)
                height: Math.round(13 * bar.unit)
                rotation: 180
                color: Design.Theme.accent
            }

            Text {
                id: nameText

                // A long name is cut smaller rather than cut off.
                readonly property real room: column.width - Math.round(70 * bar.unit)
                readonly property int fittedPixels: Math.max(bar.captionPixels, Math.floor(bar.namePixels * Math.min(1, room / Math.max(1, nameMetrics.advanceWidth))))
                width: Math.min(nameMetrics.advanceWidth + Math.round(4 * bar.unit), room)
                text: bar._name
                color: Design.Theme.textPrimary
                elide: Text.ElideRight
                font.family: Design.Typography.titleFamily
                font.pixelSize: fittedPixels
                font.letterSpacing: Design.Typography.trackingTitle
                font.capitalization: Font.AllUppercase
                font.hintingPreference: Design.Typography.titleHinting
                font.kerning: true
                style: Text.Outline
                styleColor: Qt.rgba(0, 0, 0, 0.6)
            }

            Design.IronHedera {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.round(18 * bar.unit)
                height: Math.round(13 * bar.unit)
                color: Design.Theme.accent
            }
        }

        RpgMeter {
            objectName: "rpgChampionHealth"

            width: parent.width
            height: Math.round(17 * bar.unit)
            value: bar._health
            subject: bar._shownId
            trails: true
            fillColor: Design.Theme.danger
            alarm: bar.open ? 1 : 0
            crest: false
        }

        RpgMeter {
            objectName: "rpgChampionPoise"

            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.round(parent.width * 0.62)
            height: Math.round(7 * bar.unit)
            visible: bar._poise >= 0 && !bar.slain
            value: bar._poise
            subject: bar._shownId
            fillColor: bar.open ? Design.Theme.warning : Design.Theme.accent
            crest: false
        }

        Text {
            objectName: "rpgChampionState"

            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(implicitWidth, column.width)
            text: bar.slain ? qsTr("SLAIN") : bar.guardBroken ? qsTr("GUARD BROKEN") : bar.staggered ? qsTr("STAGGERED") : bar._epithet
            visible: text.length > 0
            color: bar.slain || bar.open ? Design.Theme.warning : Design.Theme.textPrimary
            elide: Text.ElideRight
            font.family: Design.Typography.family
            font.pixelSize: bar.captionPixels
            font.weight: Design.Typography.bold
            style: Text.Outline
            styleColor: Qt.rgba(0, 0, 0, 0.6)
        }
    }
}
