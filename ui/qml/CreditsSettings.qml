import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.3
import StandardOfIron 1.0
import StandardOfIron.Design 1.0 as Design
import StandardOfIron.Core 1.0

ColumnLayout {
    id: root


    Layout.fillWidth: true
    spacing: Design.Metrics.space24

    ContributorRoster {
        Layout.fillWidth: true
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: Theme.spacingMedium

        Design.IronSectionHeading {
            Layout.fillWidth: true
            text: qsTranslate("SettingsPanel", "About")
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Theme.spacingSmall

            Label {
                text: qsTranslate("SettingsPanel", "Standard of Iron - RTS game")
                color: Design.Theme.textPrimary
                font.pixelSize: Design.Typography.bodyLarge
                font.bold: true
            }

            Label {
                text: qsTranslate("SettingsPanel", "Version %1").arg(Qt.application.version)
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.body
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Design.Theme.borderSubtle
                opacity: 0.3
                Layout.topMargin: Theme.spacingSmall
                Layout.bottomMargin: Theme.spacingSmall
            }

            Label {
                text: qsTranslate("SettingsPanel", "Third-Party Software")
                color: Design.Theme.textPrimary
                font.pixelSize: Design.Typography.bodyLarge
                font.bold: true
            }

            Label {
                text: qsTranslate("SettingsPanel", "This game uses the Qt framework, licensed under the GNU Lesser General Public License v3 (LGPL v3).")
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.body
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Label {
                text: qsTranslate("SettingsPanel", "Qt is dynamically linked, allowing you to replace Qt libraries with your own versions.")
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.body
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Label {
                text: "<a href='https://www.gnu.org/licenses/lgpl-3.0.html'>" + qsTranslate("SettingsPanel", "LGPL v3 License") + "</a> | <a href='https://www.qt.io'>" + qsTranslate("SettingsPanel", "Qt Website") + "</a>"
                color: Design.Theme.textSecondary
                linkColor: Design.Theme.accent
                font.pixelSize: Design.Typography.body
                textFormat: Text.StyledText
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                onLinkActivated: function (link) {
                    Qt.openUrlExternally(link);
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.NoButton
                    cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor
                }
            }

            Label {
                text: qsTranslate("SettingsPanel", "Music and sound effects generated with ElevenLabs under a licence that permits commercial use.")
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.body
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Label {
                text: qsTranslate("SettingsPanel", "Voice lines recorded by Adam Djellouli.")
                color: Design.Theme.textSecondary
                font.pixelSize: Design.Typography.body
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }

            Label {
                text: "<a href='https://elevenlabs.io'>" + qsTranslate("SettingsPanel", "ElevenLabs") + "</a>"
                color: Design.Theme.textSecondary
                linkColor: Design.Theme.accent
                font.pixelSize: Design.Typography.body
                textFormat: Text.StyledText
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                onLinkActivated: function (link) {
                    Qt.openUrlExternally(link);
                }

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.NoButton
                    cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor
                }
            }
        }
    }
}
