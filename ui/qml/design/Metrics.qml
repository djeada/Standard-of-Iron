pragma Singleton
import QtQuick 2.15
import StandardOfIron.Core 1.0 as Core

QtObject {
    id: root

    readonly property real uiScale: A11y.uiScale

    readonly property int space2: A11y.scaled(2)
    readonly property int space4: A11y.scaled(4)
    readonly property int space8: A11y.scaled(8)
    readonly property int space12: A11y.scaled(12)
    readonly property int space16: A11y.scaled(16)
    readonly property int space24: A11y.scaled(24)
    readonly property int space32: A11y.scaled(32)

    readonly property int radiusSmall: Core.Theme.radiusSmall
    readonly property int radiusMedium: Core.Theme.radiusMedium
    readonly property int radiusLarge: Core.Theme.radiusLarge

    readonly property int chamferSmall: 0
    readonly property int chamferMedium: 0
    readonly property int chamferLarge: A11y.scaled(2)

    readonly property int borderThin: 1
    readonly property int borderFocus: 2

    readonly property int controlHeight: A11y.scaled(36)
    readonly property int toolControlHeight: A11y.scaled(30)
    readonly property int compactControlHeight: A11y.scaled(26)
    readonly property int iconCost: A11y.scaled(12)
    readonly property int iconSmall: A11y.scaled(16)
    readonly property int iconMedium: A11y.scaled(20)

    readonly property int panelPadding: A11y.scaled(12)
    readonly property int panelPaddingCompact: A11y.scaled(8)
    readonly property int scrollBarThickness: A11y.scaled(8)

    readonly property int minTouchTarget: Math.max(A11y.scaled(32), 32)

    readonly property int tooltipWidth: A11y.scaled(320)
    readonly property int tooltipDelay: 500

    readonly property int notificationWidth: A11y.scaled(340)
    readonly property int hudZoneMargin: A11y.scaled(12)
}
