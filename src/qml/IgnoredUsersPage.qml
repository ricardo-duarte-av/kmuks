// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import pt.aguiarvieira.kmuks

/**
 * The people the account ignores (m.ignored_user_list): their messages and invites don't show, on
 * any device. Each can be let back; someone can be ignored by their ID here too.
 */
FormCard.FormCardPage {
    id: page

    required property Account account

    title: i18nc("@title", "Ignored Users")

    actions: [
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            shortcut: StandardKey.Cancel
            onTriggered: applicationWindow().pageStack.layers.pop()
        }
    ]

    property var ignored: []
    function reload() {
        const list = page.account.accountData("m.ignored_user_list").ignored_users || {}
        page.ignored = Object.keys(list).sort()
    }
    Component.onCompleted: reload()
    Connections {
        target: page.account
        function onAccountDataChanged(types) {
            if (types.indexOf("m.ignored_user_list") >= 0) {
                page.reload()
            }
        }
    }

    function done(error) {
        if (error) {
            applicationWindow().showPassiveNotification(i18nc("@info", "Could not change the ignored users: %1", error))
        }
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.largeSpacing
        FormCard.FormTextDelegate {
            text: i18nc("@info", "Messages and invites from these people are hidden on all your devices. Letting someone back can make gomuks fetch the history again.")
            textItem.wrapMode: Text.Wrap
        }
    }

    FormCard.FormHeader {
        title: i18ncp("@title:group", "%1 ignored", "%1 ignored", page.ignored.length)
    }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            visible: page.ignored.length === 0
            text: i18nc("@info", "You aren't ignoring anyone.")
        }
        Repeater {
            model: page.ignored
            delegate: FormCard.AbstractFormDelegate {
                id: row
                required property string modelData
                background: null
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: row.modelData
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                    }
                    QQC2.Button {
                        icon.name: "im-user-online"
                        text: i18nc("@action:button", "Stop Ignoring")
                        onClicked: page.account.setIgnored(row.modelData, false, page.done)
                    }
                }
            }
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Ignore someone")
    }
    FormCard.FormCard {
        FormCard.AbstractFormDelegate {
            background: null
            contentItem: RowLayout {
                QQC2.TextField {
                    id: newUser
                    Layout.fillWidth: true
                    placeholderText: i18nc("@info:placeholder", "@someone:example.org")
                    onAccepted: ignoreButton.clicked()
                }
                QQC2.Button {
                    id: ignoreButton
                    icon.name: "im-user-ignore"
                    text: i18nc("@action:button", "Ignore")
                    enabled: /^@[^:\s]+:\S+$/.test(newUser.text.trim()) && newUser.text.trim() !== page.account.userId
                    onClicked: {
                        page.account.setIgnored(newUser.text.trim(), true, page.done)
                        newUser.text = ""
                    }
                }
            }
        }
    }

    Item {
        Layout.preferredHeight: Kirigami.Units.gridUnit
    }
}
