// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/** An event's JSON, as gomuks has it, in a window of its own: highlighted, selectable, copyable. */
QQC2.ApplicationWindow {
    id: window

    required property Account account
    required property string roomId
    required property string eventId

    property string json: ""
    property string error: ""

    title: i18nc("@title:window", "Event Source")
    width: Kirigami.Units.gridUnit * 40
    height: Kirigami.Units.gridUnit * 34
    color: Kirigami.Theme.backgroundColor

    Component.onCompleted: {
        account.exec("get_event", { room_id: roomId, event_id: eventId }, false, (error, data) => {
            if (error.length > 0) {
                window.error = error
            } else {
                window.json = JSON.stringify(data, null, 2)
            }
        })
    }

    /** @p text (JSON) as HTML, coloured by kind: keys, strings, numbers, true/false/null. */
    function highlight(text) {
        const escaped = text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
        const colors = {
            key: Kirigami.Theme.linkColor,
            string: Kirigami.Theme.positiveTextColor,
            number: Kirigami.Theme.neutralTextColor,
            literal: Kirigami.Theme.negativeTextColor
        }
        const pattern = /("(?:\\u[a-fA-F0-9]{4}|\\[^u]|[^\\"])*")(\s*:)?|\b(true|false|null)\b|-?\d+(?:\.\d+)?(?:[eE][+\-]?\d+)?/g
        const colored = escaped.replace(pattern, (match, string, colon, literal) => {
            const kind = string !== undefined ? (colon !== undefined ? "key" : "string") : literal !== undefined ? "literal" : "number"
            const shown = string !== undefined ? string : match
            return "<span style=\"color: " + colors[kind] + "\">" + shown + "</span>" + (colon !== undefined ? colon : "")
        })
        return "<pre style=\"white-space: pre-wrap\">" + colored + "</pre>"
    }

    header: QQC2.ToolBar {
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing
            QQC2.Label {
                Layout.fillWidth: true
                text: window.eventId
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
                font.family: "monospace"
                opacity: 0.8
            }
            QQC2.ToolButton {
                icon.name: "edit-copy"
                text: i18nc("@action:button", "Copy")
                enabled: window.json.length > 0
                onClicked: {
                    clipboard.text = window.json
                    clipboard.selectAll()
                    clipboard.copy()
                    copied.visible = true
                    copiedTimer.restart()
                }
            }
            QQC2.Label {
                id: copied
                visible: false
                text: i18nc("@info", "Copied")
                opacity: 0.7
                Timer {
                    id: copiedTimer
                    interval: 2000
                    onTriggered: copied.visible = false
                }
            }
            QQC2.ToolButton {
                icon.name: "window-close"
                text: i18nc("@action:button", "Close")
                onClicked: window.close()
            }
        }
    }

    Shortcut {
        sequences: [StandardKey.Cancel]
        onActivated: window.close()
    }

    TextEdit {
        id: clipboard
        visible: false
    }

    QQC2.ScrollView {
        anchors.fill: parent
        visible: window.json.length > 0

        QQC2.TextArea {
            readOnly: true
            selectByMouse: true
            textFormat: TextEdit.RichText
            wrapMode: TextEdit.Wrap
            font.family: "monospace"
            text: window.json.length > 0 ? window.highlight(window.json) : ""
            background: null
        }
    }

    QQC2.BusyIndicator {
        anchors.centerIn: parent
        running: window.json.length === 0 && window.error.length === 0
    }

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: window.error.length > 0
        icon.name: "dialog-error"
        text: i18nc("@info", "Could not load the event")
        explanation: window.error
    }
}
