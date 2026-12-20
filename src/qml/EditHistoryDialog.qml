// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/** A message's versions: as first sent, then each edit (its m.replace relations), newest last. */
Kirigami.Dialog {
    id: dialog

    required property Account account
    required property string roomId
    required property string eventId
    property string original: ""

    property var versions: []
    property bool loading: true
    property string error: ""

    title: i18nc("@title:window", "Edit History")
    preferredWidth: Kirigami.Units.gridUnit * 28
    standardButtons: Kirigami.Dialog.Close

    Component.onCompleted: {
        dialog.account.exec("get_related_events", { room_id: dialog.roomId, event_id: dialog.eventId, relation_type: "m.replace" }, false,
            (error, events) => {
                dialog.loading = false
                if (error) {
                    dialog.error = error
                    return
                }
                const list = (Array.isArray(events) ? events : [])
                    .filter(e => !e.redacted_by)
                    .map(e => {
                        const content = e.decrypted || e.content || {}
                        const changed = content["m.new_content"] || content
                        return { text: changed.body || "", timestamp: e.timestamp }
                    })
                    .sort((a, b) => a.timestamp - b.timestamp)
                dialog.versions = list
            })
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            visible: dialog.loading
            running: visible
        }
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: dialog.error.length > 0
            type: Kirigami.MessageType.Error
            text: dialog.error
        }

        Repeater {
            model: dialog.loading ? [] : [{ text: dialog.original, timestamp: 0 }].concat(dialog.versions)
            delegate: ColumnLayout {
                required property var modelData
                required property int index
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                QQC2.Label {
                    text: index === 0 ? i18nc("@info", "Original")
                                      : i18nc("@info edit number and time", "Edit %1 · %2", index,
                                              new Date(modelData.timestamp).toLocaleString(Qt.locale(), Locale.ShortFormat))
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: modelData.text
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                }
                Kirigami.Separator {
                    Layout.fillWidth: true
                }
            }
        }
    }
}
