// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import pt.aguiarvieira.kmuks

/**
 * kmuks' own settings, on this computer: not shared with other gomuks clients (those are the
 * gomuks preferences, in SettingsPage).
 */
FormCard.FormCardPage {
    id: page

    title: i18nc("@title", "kmuks Settings")

    actions: [
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            shortcut: StandardKey.Cancel
            onTriggered: applicationWindow().pageStack.layers.pop()
        }
    ]

    FormCard.FormHeader {
        title: i18nc("@title:group", "Appearance")
    }
    FormCard.FormCard {
        FormCard.AbstractFormDelegate {
            background: null
            contentItem: ColumnLayout {
                spacing: Kirigami.Units.smallSpacing
                QQC2.Label {
                    Layout.fillWidth: true
                    text: i18nc("@label:slider", "Avatar size")
                }
                RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    QQC2.Slider {
                        id: avatarSlider
                        Layout.fillWidth: true
                        from: 75
                        to: 200
                        stepSize: 5
                        snapMode: QQC2.Slider.SnapAlways
                        value: AppSettings.avatarScale
                        onMoved: AppSettings.avatarScale = value
                        Accessible.name: i18nc("@label:slider", "Avatar size")
                    }
                    QQC2.Label {
                        text: i18nc("@info percent", "%1%", avatarSlider.value)
                        Layout.minimumWidth: Kirigami.Units.gridUnit * 2
                    }
                    // How it looks.
                    Rectangle {
                        Layout.preferredWidth: Math.round(Kirigami.Units.iconSizes.medium * avatarSlider.value / 100)
                        Layout.preferredHeight: Layout.preferredWidth
                        radius: width / 2
                        color: Kirigami.Theme.highlightColor
                    }
                }
            }
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Messages")
    }
    FormCard.FormCard {
        FormCard.FormRadioDelegate {
            text: i18nc("@option:radio how messages are drawn", "Flat")
            description: i18nc("@info", "Everyone's in one column. Fits more in narrow panes.")
            checked: AppSettings.messageStyle === "flat"
            onToggled: if (checked) AppSettings.messageStyle = "flat"
        }
        FormCard.FormRadioDelegate {
            text: i18nc("@option:radio how messages are drawn", "Bubbles")
            description: i18nc("@info", "Yours at the right, in the accent colour.")
            checked: AppSettings.messageStyle === "bubbles"
            onToggled: if (checked) AppSettings.messageStyle = "bubbles"
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Unread rooms")
    }
    FormCard.FormCard {
        FormCard.FormRadioDelegate {
            text: i18nc("@option:radio how unread rooms are marked", "Number of messages")
            checked: AppSettings.unreadStyle === "count"
            onToggled: if (checked) AppSettings.unreadStyle = "count"
        }
        FormCard.FormRadioDelegate {
            text: i18nc("@option:radio how unread rooms are marked", "Dot")
            checked: AppSettings.unreadStyle === "dot"
            onToggled: if (checked) AppSettings.unreadStyle = "dot"
        }
        FormCard.FormTextDelegate {
            text: i18nc("@info", "Red when you are mentioned, the accent colour for other notifications, grey otherwise.")
            textItem.wrapMode: Text.WordWrap
            textItem.font: Style.smallFont
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Rooms side by side")
    }
    FormCard.FormCard {
        Repeater {
            model: [
                { size: 1, text: i18nc("@option:radio", "One room") },
                { size: 2, text: i18nc("@option:radio", "Up to 4 rooms (2 × 2)") },
                { size: 3, text: i18nc("@option:radio", "Up to 9 rooms (3 × 3)") },
                { size: 4, text: i18nc("@option:radio", "Up to 16 rooms (4 × 4)") }
            ]
            delegate: FormCard.FormRadioDelegate {
                required property var modelData
                text: modelData.text
                checked: AppSettings.roomGrid === modelData.size
                onToggled: if (checked) AppSettings.roomGrid = modelData.size
            }
        }
        FormCard.FormTextDelegate {
            text: i18nc("@info", "A room from the list opens in the selected pane (outlined); click a pane to select it. A small window shows fewer panes.")
            textItem.wrapMode: Text.WordWrap
            textItem.font: Style.smallFont
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Behaviour")
    }
    FormCard.FormCard {
        FormCard.FormSwitchDelegate {
            text: i18nc("@option:check", "Turn emoticons into emoji")
            description: i18nc("@info", "Typing :) or :'( in a message gives 🙂 or 😢. Not in code.")
            checked: AppSettings.replaceEmoticons
            onToggled: AppSettings.replaceEmoticons = checked
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSwitchDelegate {
            text: i18nc("@option:check", "Keep running in the system tray")
            description: i18nc("@info", "Closing the window leaves kmuks running, so notifications keep coming.")
            checked: AppSettings.closeToTray
            onToggled: AppSettings.closeToTray = checked
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSpinBoxDelegate {
            label: i18nc("@label:spinbox", "Media kept on disk (MiB per account)")
            from: 50
            to: 20000
            stepSize: 50
            value: AppSettings.mediaCacheMiB
            onValueChanged: AppSettings.mediaCacheMiB = value
        }
    }

    Item {
        Layout.preferredHeight: Kirigami.Units.gridUnit
    }
}
