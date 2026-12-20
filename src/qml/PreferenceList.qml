// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import pt.aguiarvieira.kmuks

/**
 * gomuks' preferences that kmuks honours, as set in one scope (Preferences.Scope): the account
 * (all devices, shared with gomuks web and xmuks), this device, a room, or a room on this device.
 * Each shows the value that applies; one not set in this scope says where its value comes from,
 * and one set here can be reset to that.
 */
ColumnLayout {
    id: list

    required property Account account
    required property int scope
    property string roomId: ""

    readonly property Preferences prefs: account.preferences
    spacing: 0

    readonly property var scopeNames: [
        i18nc("@info preference source", "this room on this device"),
        i18nc("@info preference source", "this room"),
        i18nc("@info preference source", "this device"),
        i18nc("@info preference source", "your account"),
    ]

    readonly property var sections: [
        { title: i18nc("@title:group", "Privacy"), items: [
            { key: "send_read_receipts", name: i18nc("@option:check", "Send read receipts"),
              description: i18nc("@info", "If off, read receipts are private: only your own devices see them.") },
            { key: "send_typing_notifications", name: i18nc("@option:check", "Send typing notifications") },
        ] },
        { title: i18nc("@title:group", "Timeline"), items: [
            { key: "display_read_receipts", name: i18nc("@option:check", "Show read receipts") },
            { key: "show_date_separators", name: i18nc("@option:check", "Show date separators") },
            { key: "show_membership_events", name: i18nc("@option:check", "Show joins and leaves") },
            { key: "show_profile_changes", name: i18nc("@option:check", "Show name and avatar changes") },
            { key: "show_redacted_events", name: i18nc("@option:check", "Show deleted messages"),
              description: i18nc("@info", "Leave a placeholder where a message was deleted.") },
            { key: "show_hidden_events", name: i18nc("@option:check", "Show hidden events"),
              description: i18nc("@info", "A line for each event that is not otherwise shown (reactions, edits, unknown or unsupported events).") },
            { key: "show_inline_images", name: i18nc("@option:check", "Show custom emoji and inline images"),
              description: i18nc("@info", "If off, their description is shown instead.") },
            { key: "render_url_previews", name: i18nc("@option:check", "Show link previews") },
        ] },
        { title: i18nc("@title:group", "Media"), items: [
            { key: "show_media_previews", name: i18nc("@option:check", "Load pictures and videos at once"),
              description: i18nc("@info", "If off, they wait for a click; until then only their blurred outline shows.") },
            { key: "autoplay_gifs", name: i18nc("@option:check", "Play GIFs on their own") },
            { key: "max_image_width", name: i18nc("@label:spinbox", "Largest picture width"), suffix: " px" },
            { key: "map_provider", name: i18nc("@label:listbox", "Maps of shared locations"),
              description: i18nc("@info", "OpenStreetMap tiles are fetched from the tile server set in gomuks."),
              choices: [
                  { value: "leaflet", text: i18nc("@item:inlistbox map provider", "OpenStreetMap") },
                  { value: "google", text: i18nc("@item:inlistbox map provider", "Google (shown as a link)") },
                  { value: "none", text: i18nc("@item:inlistbox map provider", "None") },
              ] },
        ] },
        { title: i18nc("@title:group", "Composer"), items: [
            { key: "ctrl_enter_send", name: i18nc("@option:check", "Send with Ctrl+Enter"),
              description: i18nc("@info", "Enter alone starts a new line.") },
            { key: "show_room_emoji_packs", name: i18nc("@option:check", "Offer the room's emoji packs") },
            { key: "send_bundled_url_previews", name: i18nc("@option:check", "Offer previews of links in messages"),
              description: i18nc("@info", "The preview is made when asked and sent with the message.") },
        ] },
        { title: i18nc("@title:group", "Room list"), items: [
            { key: "room_list_preview", name: i18nc("@option:check", "Show message previews") },
            { key: "pin_favorites", name: i18nc("@option:check", "Keep favourites on top") },
            { key: "pin_low_priority", name: i18nc("@option:check", "Keep low priority rooms at the bottom") },
            { key: "mute_low_priority", name: i18nc("@option:check", "No unread marks in low priority rooms"),
              description: i18nc("@info", "Notifications and mentions still count.") },
            { key: "alphabetical_order", name: i18nc("@option:check", "Sort rooms by name"),
              description: i18nc("@info", "Instead of by recent activity.") },
            { key: "show_invite_avatars", name: i18nc("@option:check", "Show avatars in invitations") },
        ] },
    ]

    Repeater {
        model: list.sections
        delegate: ColumnLayout {
            id: section
            required property var modelData
            readonly property var items: modelData.items.filter(item => list.prefs.allowedIn(item.key, list.scope))
            Layout.fillWidth: true
            spacing: 0
            visible: items.length > 0

            FormCard.FormHeader {
                title: section.modelData.title
            }
            FormCard.FormCard {
                Repeater {
                    model: section.items
                    delegate: FormCard.AbstractFormDelegate {
                        id: row
                        required property var modelData
                        readonly property string key: modelData.key
                        // Re-read whenever any preference changes.
                        readonly property int revision: list.prefs.revision
                        readonly property var own: revision >= 0 ? list.prefs.getIn(key, list.scope, list.roomId) : undefined
                        readonly property bool setHere: own !== undefined && own !== null
                        readonly property var effective: revision >= 0 ? list.prefs.get(key, list.roomId) : undefined
                        readonly property int source: revision >= 0 ? list.prefs.sourceOf(key, list.roomId) : -1
                        readonly property bool isNumber: typeof effective === "number"
                        readonly property bool isChoice: !!modelData.choices

                        Layout.fillWidth: true
                        background: null
                        Accessible.name: modelData.name
                        onClicked: {
                            if (!isNumber && !isChoice) {
                                toggle.toggle()
                                toggle.toggled()
                            }
                        }

                        contentItem: RowLayout {
                            spacing: Kirigami.Units.largeSpacing
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: Kirigami.Units.smallSpacing
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: row.modelData.name
                                    wrapMode: Text.Wrap
                                }
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    visible: text.length > 0
                                    text: row.modelData.description || ""
                                    wrapMode: Text.Wrap
                                    font: Kirigami.Theme.smallFont
                                    color: Kirigami.Theme.disabledTextColor
                                }
                                QQC2.Label {
                                    Layout.fillWidth: true
                                    text: row.setHere ? i18nc("@info", "Set here")
                                        : row.source >= 0 ? i18nc("@info", "From %1", list.scopeNames[row.source])
                                        : i18nc("@info", "Default")
                                    font: Kirigami.Theme.smallFont
                                    color: row.setHere ? Kirigami.Theme.positiveTextColor : Kirigami.Theme.disabledTextColor
                                }
                            }
                            QQC2.ToolButton {
                                visible: row.setHere
                                icon.name: "edit-reset"
                                text: i18nc("@action:button", "Reset")
                                display: QQC2.AbstractButton.IconOnly
                                onClicked: list.prefs.clearIn(row.key, list.scope, list.roomId)
                                QQC2.ToolTip.text: i18nc("@info:tooltip", "Use the value from elsewhere again")
                                QQC2.ToolTip.visible: hovered
                                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                            }
                            QQC2.ComboBox {
                                visible: row.isChoice
                                model: row.modelData.choices || []
                                textRole: "text"
                                valueRole: "value"
                                currentIndex: row.isChoice ? Math.max(0, indexOfValue(row.effective)) : -1
                                opacity: row.setHere ? 1 : 0.6
                                Accessible.name: row.modelData.name
                                onActivated: list.prefs.setIn(row.key, list.scope, currentValue, list.roomId)
                            }
                            QQC2.Switch {
                                id: toggle
                                visible: !row.isNumber && !row.isChoice
                                checked: row.effective === true
                                // An inherited value looks fainter until it's set here.
                                opacity: row.setHere ? 1 : 0.6
                                Accessible.name: row.modelData.name
                                onToggled: list.prefs.setIn(row.key, list.scope, checked, list.roomId)
                            }
                            QQC2.SpinBox {
                                visible: row.isNumber
                                from: 80
                                to: 1920
                                stepSize: 20
                                editable: true
                                value: row.isNumber ? row.effective : 0
                                opacity: row.setHere ? 1 : 0.6
                                textFromValue: (value, locale) => Number(value).toLocaleString(locale, "f", 0) + (row.modelData.suffix || "")
                                valueFromText: (text, locale) => Number.fromLocaleString(locale, text.replace(row.modelData.suffix || "", "").trim())
                                Accessible.name: row.modelData.name
                                onValueModified: list.prefs.setIn(row.key, list.scope, value, list.roomId)
                            }
                        }
                    }
                }
            }
        }
    }
}
