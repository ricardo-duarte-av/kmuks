// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import pt.aguiarvieira.kmuks

/** gomuks' preferences for one room, in the side panel: for all devices, or this one only. */
Kirigami.ScrollablePage {
    id: page

    required property Account account
    required property string roomId
    property string roomName: ""

    title: i18nc("@title", "Room Preferences")
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    header: PaneHeader {
        page: page
    }
    leftPadding: 0
    rightPadding: 0

    actions: [
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: applicationWindow().mainView.closeSidePanel()
        }
    ]

    ColumnLayout {
        spacing: 0

        FormCard.FormCard {
            Layout.topMargin: Kirigami.Units.largeSpacing
            FormCard.FormTextDelegate {
                text: page.roomName.length > 0
                      ? i18nc("@info", "These override your general preferences in %1.", page.roomName)
                      : i18nc("@info", "These override your general preferences in this room.")
                textItem.wrapMode: Text.Wrap
            }
            FormCard.FormComboBoxDelegate {
                id: scopeBox
                text: i18nc("@label:listbox", "Applies to")
                textRole: "text"
                valueRole: "scope"
                model: [
                    { text: i18nc("@item:inlistbox", "This room on all your devices"), scope: Preferences.RoomAccount },
                    { text: i18nc("@item:inlistbox", "This room on this device"), scope: Preferences.RoomDevice },
                ]
                currentIndex: 0
            }
        }

        PreferenceList {
            Layout.fillWidth: true
            account: page.account
            roomId: page.roomId
            scope: scopeBox.currentValue !== undefined ? scopeBox.currentValue : Preferences.RoomAccount
        }

        Item {
            Layout.preferredHeight: Kirigami.Units.gridUnit
        }
    }
}
