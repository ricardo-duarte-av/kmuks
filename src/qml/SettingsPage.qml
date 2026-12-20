// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import pt.aguiarvieira.kmuks

/**
 * Settings: kmuks' own (this computer), then gomuks' preferences for the account, either for all
 * its devices (shared with gomuks web and xmuks) or this device only.
 */
FormCard.FormCardPage {
    id: page

    required property Account account

    title: i18nc("@title", "Settings")

    actions: [
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            shortcut: StandardKey.Cancel
            onTriggered: applicationWindow().pageStack.layers.pop()
        }
    ]

    FormCard.FormHeader {
        title: i18nc("@title:group", "kmuks")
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

    FormCard.FormHeader {
        title: i18nc("@title:group", "gomuks preferences")
    }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: i18nc("@info", "Shared with gomuks web and xmuks. A room can override them in its details.")
            textItem.wrapMode: Text.Wrap
        }
        FormCard.FormComboBoxDelegate {
            id: scopeBox
            text: i18nc("@label:listbox", "Applies to")
            textRole: "text"
            valueRole: "scope"
            model: [
                { text: i18nc("@item:inlistbox", "All your devices"), scope: Preferences.Account },
                { text: i18nc("@item:inlistbox", "This device only"), scope: Preferences.Device },
            ]
            currentIndex: 0
        }
    }

    PreferenceList {
        Layout.fillWidth: true
        account: page.account
        scope: scopeBox.currentValue !== undefined ? scopeBox.currentValue : Preferences.Account
    }

    Item {
        Layout.preferredHeight: Kirigami.Units.gridUnit
    }
}
