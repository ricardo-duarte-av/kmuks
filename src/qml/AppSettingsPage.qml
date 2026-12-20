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
        title: i18nc("@title:group", "Behaviour")
    }
    FormCard.FormCard {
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
