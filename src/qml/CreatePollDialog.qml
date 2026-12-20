// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

/** Asks for a poll: the question, two or more answers, and how it is answered. */
Kirigami.Dialog {
    id: dialog

    readonly property string question: questionField.text.trim()
    readonly property var answers: {
        const result = []
        for (let i = 0; i < answerModel.count; ++i) {
            const text = answerModel.get(i).text.trim()
            if (text.length > 0) {
                result.push(text)
            }
        }
        return result
    }
    readonly property int maxSelections: multiple.checked ? answers.length : 1
    readonly property bool disclosed: !hidden.checked

    title: i18nc("@title:window", "Create a Poll")
    preferredWidth: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.Cancel
    customFooterActions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Create Poll")
            icon.name: "document-send"
            enabled: dialog.question.length > 0 && dialog.answers.length >= 2
            onTriggered: dialog.accept()
        }
    ]

    ListModel {
        id: answerModel
        ListElement { text: "" }
        ListElement { text: "" }
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.TextField {
            id: questionField
            Layout.fillWidth: true
            placeholderText: i18nc("@info:placeholder", "Question")
            Accessible.name: i18nc("@label", "Question")
            Component.onCompleted: forceActiveFocus()
        }

        Repeater {
            model: answerModel
            delegate: RowLayout {
                required property int index
                required property string text
                Layout.fillWidth: true
                QQC2.TextField {
                    Layout.fillWidth: true
                    text: parent.text
                    placeholderText: i18nc("@info:placeholder", "Answer %1", parent.index + 1)
                    Accessible.name: placeholderText
                    onTextEdited: {
                        answerModel.setProperty(parent.index, "text", text)
                        // Always one empty answer at the end, for the next.
                        if (parent.index === answerModel.count - 1 && text.length > 0 && answerModel.count < 20) {
                            answerModel.append({ text: "" })
                        }
                    }
                }
                QQC2.ToolButton {
                    icon.name: "list-remove"
                    text: i18nc("@action:button", "Remove Answer")
                    display: QQC2.AbstractButton.IconOnly
                    enabled: answerModel.count > 2
                    onClicked: answerModel.remove(parent.index)
                }
            }
        }

        QQC2.CheckBox {
            id: multiple
            text: i18nc("@option:check", "Allow choosing more than one answer")
        }
        QQC2.CheckBox {
            id: hidden
            text: i18nc("@option:check", "Hide the results until the poll ends")
        }
    }
}
