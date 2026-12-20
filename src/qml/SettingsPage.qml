// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import pt.aguiarvieira.kmuks

/**
 * gomuks' preferences for the account, either for all its devices (shared with gomuks web and
 * xmuks) or this device only. kmuks' own settings are in AppSettingsPage.
 */
FormCard.FormCardPage {
    id: page

    required property Account account

    title: i18nc("@title", "gomuks Preferences")

    actions: [
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            shortcut: StandardKey.Cancel
            onTriggered: applicationWindow().pageStack.layers.pop()
        }
    ]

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
