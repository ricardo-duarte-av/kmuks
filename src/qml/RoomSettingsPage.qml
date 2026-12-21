// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import org.kde.kirigamiaddons.components as Components
import pt.aguiarvieira.kmuks

/**
 * A room's settings: what everyone sees (name, topic, avatar), who may join and read, its
 * addresses, encryption, widgets, and how it notifies. What the user may not change is shown
 * but can't be edited.
 */
FormCard.FormCardPage {
    id: page

    required property Account account
    required property string roomId

    title: i18nc("@title", "Room Settings")
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    actions: [
        // Opened on its own (not over the room's details): closed with the panel.
        Kirigami.Action {
            visible: page.QQC2.StackView.index === 0
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: applicationWindow().mainView.closeSidePanel()
        }
    ]
    header: PaneHeader {
        page: page
    }

    readonly property RoomSettings settings: RoomSettings {
        account: page.account
        roomId: page.roomId
    }
    property bool published: false
    property bool publishedKnown: false

    /** Reports @p error, if any, the way all changes here do. */
    function done(error) {
        if (error) {
            applicationWindow().showPassiveNotification(i18nc("@info", "Could not change the room: %1", error))
        }
    }

    Component.onCompleted: settings.loadPublished((isPublished, error) => {
        page.published = isPublished
        page.publishedKnown = !error
    })

    FileDialog {
        id: avatarDialog
        title: i18nc("@title:window", "Choose the Room's Picture")
        nameFilters: [i18nc("@item:inlistbox", "Pictures (*.png *.jpg *.jpeg *.webp *.gif)")]
        onAccepted: {
            avatarBusy.running = true
            page.account.transfers.uploadPublic(selectedFile, (mxc, error) => {
                avatarBusy.running = false
                if (error) {
                    page.done(error)
                    return
                }
                page.settings.setAvatar(mxc, page.done)
            })
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "General")
    }
    FormCard.FormCard {
        FormCard.AbstractFormDelegate {
            background: null
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                RoundAvatar {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.huge
                    Layout.preferredHeight: Kirigami.Units.iconSizes.huge
                    name: page.settings.name
                    source: page.settings.avatar
                    QQC2.BusyIndicator {
                        id: avatarBusy
                        anchors.centerIn: parent
                        running: false
                        visible: running
                    }
                }
                ColumnLayout {
                    QQC2.Button {
                        enabled: page.settings.canSetAvatar && !avatarBusy.running
                        icon.name: "document-open"
                        text: i18nc("@action:button", "Choose Picture…")
                        onClicked: avatarDialog.open()
                    }
                    QQC2.Button {
                        visible: page.settings.avatar.toString().length > 0
                        enabled: page.settings.canSetAvatar
                        icon.name: "edit-delete-remove"
                        text: i18nc("@action:button", "Remove Picture")
                        onClicked: page.settings.setAvatar("", page.done)
                    }
                }
            }
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormTextFieldDelegate {
            id: nameField
            label: i18nc("@label:textbox", "Name")
            text: page.settings.name
            enabled: page.settings.canSetName
            onAccepted: page.settings.setName(text, page.done)
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormTextAreaDelegate {
            id: topicField
            label: i18nc("@label:textbox", "Topic")
            text: page.settings.topic
            enabled: page.settings.canSetTopic
        }
        FormCard.FormButtonDelegate {
            visible: page.settings.canSetName || page.settings.canSetTopic
            enabled: nameField.text !== page.settings.name || topicField.text !== page.settings.topic
            icon.name: "document-save"
            text: i18nc("@action:button", "Save Name and Topic")
            onClicked: {
                if (nameField.text !== page.settings.name) {
                    page.settings.setName(nameField.text, page.done)
                }
                if (topicField.text !== page.settings.topic) {
                    page.settings.setTopic(topicField.text, page.done)
                }
            }
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Notifications")
    }
    FormCard.FormCard {
        Repeater {
            model: [
                { level: "default", text: i18nc("@option:radio", "Default"),
                  description: i18nc("@info", "As your notification settings say for rooms like this one.") },
                { level: "all", text: i18nc("@option:radio", "All messages") },
                { level: "mentions", text: i18nc("@option:radio", "Mentions and keywords") },
                { level: "mute", text: i18nc("@option:radio", "Mute"), description: i18nc("@info", "Not even mentions.") },
            ]
            delegate: FormCard.FormRadioDelegate {
                required property var modelData
                text: modelData.text
                description: modelData.description || ""
                checked: page.settings.notificationLevel === modelData.level
                onToggled: if (checked) {
                    page.settings.setNotificationLevel(modelData.level, page.done)
                }
            }
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Access")
        visible: !page.settings.isDirect
    }
    FormCard.FormCard {
        visible: !page.settings.isDirect
        FormCard.FormComboBoxDelegate {
            id: joinRule
            text: i18nc("@label:listbox", "Who may join")
            enabled: page.settings.canSetJoinRule
            textRole: "text"
            valueRole: "value"
            model: [
                { value: "invite", text: i18nc("@item:inlistbox", "Only people invited") },
                { value: "knock", text: i18nc("@item:inlistbox", "People who ask, once let in") },
                { value: "restricted", text: i18nc("@item:inlistbox", "Members of its spaces") },
                { value: "public", text: i18nc("@item:inlistbox", "Anyone") },
            ]
            currentIndex: Math.max(0, indexOfValue(page.settings.joinRule === "knock_restricted" ? "restricted" : page.settings.joinRule))
            onActivated: page.settings.setJoinRule(currentValue, page.done)
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSwitchDelegate {
            text: i18nc("@option:check", "Listed in the room directory")
            description: i18nc("@info", "Of your server, for people looking for rooms.")
            enabled: page.publishedKnown && page.settings.canSetAliases
            checked: page.published
            onToggled: {
                const wanted = checked
                page.settings.setPublished(wanted, error => {
                    page.done(error)
                    if (!error) {
                        page.published = wanted
                    }
                })
            }
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormComboBoxDelegate {
            text: i18nc("@label:listbox", "Who may read the history")
            enabled: page.settings.canSetHistoryVisibility
            textRole: "text"
            valueRole: "value"
            model: [
                { value: "world_readable", text: i18nc("@item:inlistbox", "Anyone") },
                { value: "shared", text: i18nc("@item:inlistbox", "Members, all of it") },
                { value: "invited", text: i18nc("@item:inlistbox", "Members, since they were invited") },
                { value: "joined", text: i18nc("@item:inlistbox", "Members, since they joined") },
            ]
            currentIndex: Math.max(0, indexOfValue(page.settings.historyVisibility))
            onActivated: page.settings.setHistoryVisibility(currentValue, page.done)
        }
        FormCard.FormDelegateSeparator {
            visible: guests.visible
        }
        FormCard.FormSwitchDelegate {
            id: guests
            visible: page.settings.joinRule === "public"
            text: i18nc("@option:check", "Guests may join")
            description: i18nc("@info", "People without an account on a server.")
            enabled: page.settings.canSetGuestAccess
            checked: page.settings.guestAccess
            onToggled: page.settings.setGuestAccess(checked, page.done)
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Addresses")
        visible: !page.settings.isDirect
    }
    FormCard.FormCard {
        visible: !page.settings.isDirect
        FormCard.FormComboBoxDelegate {
            id: mainAlias
            readonly property var aliases: {
                const all = [page.settings.canonicalAlias].concat(page.settings.altAliases).filter(a => a && a.length > 0)
                return all.filter((a, i) => all.indexOf(a) === i)
            }
            visible: aliases.length > 0
            text: i18nc("@label:listbox", "Main address")
            enabled: page.settings.canSetAliases
            model: aliases
            currentIndex: Math.max(0, aliases.indexOf(page.settings.canonicalAlias))
            onActivated: page.settings.setAliases(currentText, aliases, page.done)
        }
        Repeater {
            model: page.settings.altAliases
            delegate: FormCard.FormTextDelegate {
                required property string modelData
                text: modelData
                trailing: QQC2.ToolButton {
                    visible: page.settings.canSetAliases
                    icon.name: "list-remove"
                    text: i18nc("@action:button", "Remove Address")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: page.settings.setAliases(page.settings.canonicalAlias,
                                                        page.settings.altAliases.filter(a => a !== modelData), page.done)
                }
            }
        }
        FormCard.FormDelegateSeparator {
            visible: mainAlias.visible
        }
        FormCard.FormTextFieldDelegate {
            id: newAlias
            visible: page.settings.canSetAliases
            label: i18nc("@label:textbox", "New address")
            placeholderText: "#name:" + page.account.userId.substring(page.account.userId.indexOf(":") + 1)
            onAccepted: addAlias.clicked()
        }
        FormCard.FormButtonDelegate {
            id: addAlias
            visible: page.settings.canSetAliases
            enabled: /^#[^:\s]+:\S+$/.test(newAlias.text.trim())
            icon.name: "list-add"
            text: i18nc("@action:button", "Add Address")
            onClicked: {
                const alias = newAlias.text.trim()
                page.settings.createAlias(alias, error => {
                    if (error) {
                        page.done(error)
                        return
                    }
                    newAlias.text = ""
                    // Published in the room too; the first one becomes the main address.
                    const canonical = page.settings.canonicalAlias || alias
                    page.settings.setAliases(canonical, page.settings.altAliases.concat(canonical === alias ? [] : [alias]), page.done)
                })
            }
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Encryption")
    }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            icon.name: page.settings.encrypted ? "lock" : "unlock"
            text: page.settings.encrypted ? i18nc("@info", "Messages are end-to-end encrypted")
                                          : i18nc("@info", "Messages are not encrypted")
            description: page.settings.encrypted ? i18nc("@info", "Encryption can't be turned off again.") : ""
        }
        FormCard.FormButtonDelegate {
            visible: page.settings.canEnableEncryption
            icon.name: "lock"
            text: i18nc("@action:button", "Turn On Encryption…")
            onClicked: encryptionPrompt.open()
        }
    }

    Kirigami.PromptDialog {
        id: encryptionPrompt
        title: i18nc("@title:dialog", "Turn On Encryption?")
        subtitle: i18nc("@info", "Once on, encryption can't be turned off. Bridges and bots that can't read encrypted messages will stop working here.")
        standardButtons: Kirigami.Dialog.Cancel
        customFooterActions: Kirigami.Action {
            text: i18nc("@action:button", "Turn On")
            icon.name: "lock"
            onTriggered: {
                page.settings.enableEncryption(page.done)
                encryptionPrompt.close()
            }
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Widgets")
        visible: page.settings.widgets.length > 0
    }
    FormCard.FormCard {
        visible: page.settings.widgets.length > 0
        Repeater {
            model: page.settings.widgets
            delegate: FormCard.FormButtonDelegate {
                required property var modelData
                icon.name: "internet-services"
                text: modelData.name
                description: modelData.url
                onClicked: Qt.openUrlExternally(modelData.url)
            }
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Advanced")
    }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            text: i18nc("@label", "Room ID")
            description: page.roomId
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormTextDelegate {
            text: i18nc("@label", "Room version")
            description: page.settings.roomVersion
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            icon.name: "security-high"
            text: i18nc("@action:button", "Permissions")
            description: page.settings.canSetPowerLevels ? i18nc("@info", "Who can do what") : i18nc("@info", "Who can do what (you can only look)")
            onClicked: page.QQC2.StackView.view.push(Qt.resolvedUrl("RoomPermissionsPage.qml"), { account: page.account, roomId: page.roomId })
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormButtonDelegate {
            icon.name: "code-context"
            text: i18nc("@action:button", "Room State")
            description: i18nc("@info", "The room's state events, as they are")
            onClicked: page.QQC2.StackView.view.push(Qt.resolvedUrl("RoomStatePage.qml"), { account: page.account, roomId: page.roomId })
        }
    }
}
