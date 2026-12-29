import QtQuick 2.15
import StandardOfIron.Design 1.0 as Design

// One stone of the wall. It carries one thing, its words are painted on its face, and
// the thing is what you click. A red ring lies around the one that is chosen.
Item {
    id: stone

    property real unit: 1
    property string nation: ""
    property int pattern: 0

    property string words: ""
    property string small_words: ""
    // What the thing is called, where the wall is too crowded to write it down.
    property string called: words
    // A price, in place of the small words: [{ key, amount, lacking }]
    property var costs: []
    // The words are a sentence and may take two lines.
    property bool sentence: false
    property bool compact_order: false
    // Words that would make the stone longer than this are set in two lines.
    property real most_width: 0
    readonly property string set_words: set_in_lines(words)
    readonly property bool two_lines: set_words.includes("\n")
    readonly property real two_line_letters: 20 / 27
    // The same as they are painted: on a crowded wall letters stop shrinking before the stones do.
    readonly property int two_line_size: Design.Typography.painted(WallStyle.letter_height * two_line_letters, unit)
    readonly property int two_line_step: Math.round(Math.max(19 * unit, 0.87 * two_line_size))
    readonly property real two_line_share: Math.max(two_line_letters, two_line_size / (WallStyle.letter_height * unit))

    // The words are written in red: something runs short, or out.
    property bool pressing: false

    property real least_width: 0
    // How far the thing rises above the stone, for the pointer.
    property real rise: 88
    property bool live: true
    property bool possible: true
    property bool chosen: false
    property bool pointed_out: false
    property string about: ""
    property alias tooltip: slip

    // What stands on the stone. The origin is the point under its feet.
    default property alias thing: place.data

    signal taken(int button)
    signal double_taken
    signal refused

    readonly property bool lit: pointer.containsMouse || activeFocus
    readonly property bool priced: costs.length > 0
    // The same whether the stone is laid or not, else the pages of a wall would not add up.
    readonly property real words_width: Math.max(sentence ? 0 : (length_with(words) - 24) * unit, priced ? price.implicitWidth : small_line.implicitWidth)
    readonly property bool cut_off: main_line.truncated || small_line.truncated || main_line.contentWidth > width - 6 * unit

    // The words as they are painted: in one line, or parted where both lines come out shortest.
    function set_in_lines(words) {
        if (!stone.most_width || WallStyle.length_of(words) + 24 <= stone.most_width)
            return words;
        const parts = words.replace(/[ -]/g, gap => gap + "\n").split("\n");
        const settings = parts.slice(1).map((part, index) => parts.slice(0, index + 1).join("").trim() + "\n" + parts.slice(index + 1).join(""));
        return settings.reduce((best, setting) => best === "" || stone.longest_line(setting) < stone.longest_line(best) ? setting : best, "") || words;
    }

    function longest_line(setting) {
        return Math.max(...setting.split("\n").map(line => WallStyle.length_of(line)));
    }

    // How long the stone has to be, in units, to carry these words in its first line. The
    // second line makes do with that: it changes while the stone is being clicked.
    function length_with(words) {
        const setting = stone.set_in_lines(words);
        return Math.max(stone.least_width, stone.longest_line(setting) * (setting.includes("\n") ? stone.two_line_share : 1) + 24);
    }

    // How long it has to be for a second line that never changes, like the name of the goods.
    function small_length(words) {
        return WallStyle.length_of(words) * 0.74 + 10;
    }

    function take(button) {
        if (!stone.live)
            return;
        if (stone.possible)
            stone.taken(button);
        else
            stone.refused();
    }

    implicitWidth: Math.round(Math.max(least_width * unit, words_width + 24 * unit))
    implicitHeight: Math.round(WallStyle.stone_height * unit)
    width: implicitWidth
    height: implicitHeight
    activeFocusOnTab: live

    Accessible.role: live ? Accessible.Button : Accessible.StaticText
    Accessible.name: stone.called + (stone.small_words !== "" ? ", " + stone.small_words : "")
    Accessible.description: stone.about
    Accessible.focusable: live
    Accessible.onPressAction: stone.take(Qt.LeftButton)
    Keys.onSpacePressed: stone.take(Qt.LeftButton)
    Keys.onReturnPressed: stone.take(Qt.LeftButton)
    Keys.onEnterPressed: stone.take(Qt.LeftButton)

    // Two worn ends, and a middle as long as it has to be.
    component Piece: Image {
        height: stone.height
        source: WallStyle.stone(stone.nation, stone.pattern)
        mipmap: true
    }

    readonly property real end: Math.min(width / 2, 30 * unit)

    Piece {
        width: stone.end
        sourceClipRect: Qt.rect(0, 0, 60, 220)
    }
    Piece {
        x: stone.end
        width: stone.width - 2 * stone.end
        sourceClipRect: Qt.rect(60, 0, Math.max(20, Math.min(320, Math.round(width / stone.unit * 2))), 220)
    }
    Piece {
        x: stone.width - stone.end
        width: stone.end
        sourceClipRect: Qt.rect(380, 0, 60, 220)
    }

    Image {
        id: ring

        x: (stone.width - width) / 2
        y: (stone.compact_order ? 37 : WallStyle.feet) * stone.unit - height / 2
        width: Math.min(stone.width - 10 * stone.unit, 88 * stone.unit)
        height: 26 * stone.unit
        source: "qrc:/assets/ui/wall/ring.png"
        visible: stone.chosen || stone.pointed_out
        mipmap: true

        SequentialAnimation on opacity  {
            running: stone.pointed_out && !stone.chosen && !Design.A11y.reducedMotion
            loops: Animation.Infinite
            onRunningChanged: {
                if (!running)
                    ring.opacity = 1;
            }

            NumberAnimation {
                to: 0.25
                duration: 700
                easing.type: Easing.InOutQuad
            }
            NumberAnimation {
                to: 1
                duration: 700
                easing.type: Easing.InOutQuad
            }
        }
    }

    // Who is pointed at steps up.
    Item {
        id: place

        x: Math.round(stone.width / 2)
        y: Math.round(WallStyle.feet * stone.unit) - (stone.lit && stone.live && stone.possible ? 4 * stone.unit : 0)

        Behavior on y  {
            enabled: !Design.A11y.reducedMotion

            NumberAnimation {
                duration: 90
                easing.type: Easing.OutQuad
            }
        }
    }

    Text {
        id: main_line

        // Two lines of a name stand on the same two lines in every script, however tall its letters.
        y: stone.compact_order ? Math.round(53 * stone.unit - height / 2) : stone.two_lines ? Math.round(61 * stone.unit - stone.two_line_step / 2 - baselineOffset) : Math.round((stone.sentence ? 55 : 59) * stone.unit - height / 2)
        width: stone.width - (stone.sentence ? 22 : 10) * stone.unit
        height: stone.sentence ? 42 * stone.unit : implicitHeight
        verticalAlignment: Text.AlignVCenter
        anchors.horizontalCenter: parent.horizontalCenter
        horizontalAlignment: Text.AlignHCenter
        text: stone.set_words
        textFormat: Text.PlainText
        color: stone.pressing && stone.possible ? WallStyle.paint : stone.possible ? WallStyle.ink(stone.nation) : WallStyle.faded_ink(stone.nation)
        font.family: Design.Typography.family
        font.pixelSize: stone.two_lines ? stone.two_line_size : Design.Typography.painted(stone.compact_order ? 20 : WallStyle.letter_height, stone.unit)
        fontSizeMode: stone.sentence ? Text.Fit : stone.two_lines ? Text.FixedSize : Text.HorizontalFit
        lineHeightMode: stone.two_lines ? Text.FixedHeight : Text.ProportionalHeight
        lineHeight: stone.two_lines ? stone.two_line_step : stone.sentence ? 0.84 : 1
        wrapMode: stone.sentence ? Text.WordWrap : Text.NoWrap
        // A sentence may break as often as it likes: its height keeps it to two lines, and
        // only so does Qt make the letters smaller before it cuts the words off.
        maximumLineCount: stone.sentence ? 9 : stone.two_lines ? 2 : 1
        minimumPixelSize: stone.compact_order ? 10 : stone.sentence ? Math.max(12, Math.round(16 * stone.unit)) : Math.round(19 * stone.unit)
        font.bold: true
        elide: stone.two_lines ? Text.ElideNone : Text.ElideRight
    }

    Text {
        id: small_line

        y: Math.round((stone.compact_order ? 16 : 85) * stone.unit - height / 2)
        width: stone.width - 8 * stone.unit
        anchors.horizontalCenter: parent.horizontalCenter
        horizontalAlignment: stone.compact_order ? Text.AlignLeft : Text.AlignHCenter
        visible: !stone.priced && text !== ""
        text: stone.small_words
        textFormat: Text.PlainText
        color: main_line.color
        font.family: Design.Typography.family
        font.pixelSize: Design.Typography.painted(19.5, stone.unit)
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: Math.max(11, Math.round(16 * stone.unit))
        font.bold: true
        elide: Text.ElideRight
    }

    Row {
        id: price

        y: Math.round(85 * stone.unit - height / 2)
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 7 * stone.unit
        visible: stone.priced

        Repeater {
            model: stone.costs.length

            delegate: Row {
                required property int index
                readonly property var cost: stone.costs[index] || ({})

                spacing: 2 * stone.unit

                Image {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 21 * stone.unit
                    height: width
                    source: parent.cost.key ? "qrc:/assets/visuals/miniatures/costs/" + parent.cost.key + ".png" : ""
                    fillMode: Image.PreserveAspectFit
                    mipmap: true
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: parent.cost.amount !== undefined ? parent.cost.amount : ""
                    color: parent.cost.lacking ? WallStyle.paint : main_line.color
                    font.family: Design.Typography.family
                    font.pixelSize: Design.Typography.painted(19.5, stone.unit)
                    font.bold: true
                    font.underline: !!parent.cost.lacking
                }
            }
        }
    }

    MouseArea {
        id: pointer

        x: 0
        y: -stone.rise * stone.unit
        width: stone.width
        height: stone.height - y
        enabled: stone.live
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: stone.possible ? Qt.PointingHandCursor : Qt.ForbiddenCursor
        onClicked: function (mouse) {
            stone.take(mouse.button);
        }
        onDoubleClicked: stone.double_taken()
    }

    Design.IronCommandTooltip {
        id: slip

        parent: stone
        y: -height - stone.rise * stone.unit - Design.Metrics.space4
        visible: stone.lit && stone.visible && (title !== "" || hasBody)
        // A task is read out in full below; its first words need not stand over it.
        title: stone.sentence && stone.about !== "" ? "" : stone.words
    }
}
