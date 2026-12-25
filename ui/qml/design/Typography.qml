pragma Singleton
import QtQuick 2.15
import StandardOfIron.Core 1.0 as Core

QtObject {
    id: root

    // Alegreya Sans for everything read, Alegreya for headings: a humanist pair
    // drawn from the calligraphic hand, so the interface reads like something
    // written rather than set by a machine, and it ships with the game.
    readonly property list<FontLoader> textFaces: [
        FontLoader {
            source: "qrc:/assets/fonts/AlegreyaSans-Regular.ttf"
        },
        FontLoader {
            source: "qrc:/assets/fonts/AlegreyaSans-Medium.ttf"
        },
        FontLoader {
            source: "qrc:/assets/fonts/AlegreyaSans-Bold.ttf"
        },
        FontLoader {
            source: "qrc:/assets/fonts/AlegreyaSans-Italic.ttf"
        },
        FontLoader {
            source: "qrc:/assets/fonts/Alegreya-Regular.ttf"
        },
        FontLoader {
            source: "qrc:/assets/fonts/Alegreya-Bold.ttf"
        }
    ]

    readonly property string family: Core.Theme.textFamily
    readonly property string displayFamily: "Alegreya"

    readonly property FontLoader brandFont: FontLoader {
        source: "qrc:/assets/fonts/StandardIronDisplay-Bold.ttf"
    }

    readonly property string titleFamily: (root.brandFont.status === FontLoader.Ready && root.brandFont.name.length > 0) ? root.brandFont.name : root.displayFamily

    readonly property int minimumSize: 13
    // Alegreya Sans has a short x-height (0.46 em against Noto's 0.54), so the
    // text scale is set a step larger to read at the same size.
    readonly property real textFaceScale: 1.12

    function scaled(px) {
        return Math.max(root.minimumSize, Math.round(A11y.scaledFont(px) * root.textFaceScale));
    }

    function display(px) {
        return A11y.scaledFont(px);
    }

    // Letters painted on something that is measured for a screen 1440 high, like the wall
    // of a battle. The unit is that thing's own and holds the interface scale already.
    function painted(px, unit) {
        return Math.max(root.minimumSize, Math.round(px * unit));
    }

    readonly property int eyebrow: scaled(12)
    readonly property int caption: scaled(13)
    readonly property int label: scaled(15)
    readonly property int body: scaled(16)
    readonly property int bodyLarge: scaled(19)
    readonly property int subheading: scaled(21)
    readonly property int heading: scaled(24)
    readonly property int title: display(32)
    readonly property int hero: display(40)

    readonly property int glyphSmall: display(28)
    readonly property int glyph: display(44)
    readonly property int glyphLarge: display(56)

    readonly property int regular: Font.Normal
    readonly property int medium: Font.DemiBold
    readonly property int bold: Font.Bold
    readonly property int titleHinting: Font.PreferVerticalHinting
    readonly property real trackingWide: 1.5

    readonly property real trackingTitle: 0.6
    readonly property real trackingHero: 1.0
    readonly property real trackingNormal: 0.0
}
