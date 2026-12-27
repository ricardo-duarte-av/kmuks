// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/** What is drawn behind the rich text of @c edit, a TextEdit this is a child of: pills and quotes. */
Item {
    id: root

    required property TextEdit edit
    required property Account account
    /** The left padding of the tables that are quotes; 0: none are. */
    property int quoteIndent: 0

    z: -1

    Connections {
        target: root.edit
        function onContentSizeChanged() {
            textBoxes.update()
        }
        function onWidthChanged() {
            textBoxes.update()
        }
    }
    TextBoxes {
        id: textBoxes
        document: root.edit.textDocument
        indent: root.quoteIndent
        pillPadding: Style.pillPadding
    }
    Repeater {
        model: textBoxes.boxes
        delegate: Rectangle {
            required property rect modelData
            x: modelData.x
            y: modelData.y
            width: modelData.width
            height: modelData.height
            radius: Style.rowRadius
            color: Qt.alpha(Kirigami.Theme.textColor, 0.06)
            Rectangle {
                x: 4
                y: 4
                width: 3
                height: parent.height - 8
                radius: 1.5
                color: Kirigami.Theme.highlightColor
            }
        }
    }
    // Over the quotes' boxes.
    Repeater {
        model: textBoxes.pills
        delegate: Rectangle {
            required property var modelData
            x: modelData.rect.x
            y: modelData.rect.y
            width: modelData.rect.width
            height: modelData.rect.height
            radius: height / 2
            // In the colour of the user's name; this account's user stands out.
            readonly property string linkedId: Style.linkedId(root.account, modelData.link)
            color: Style.colorFor(linkedId)
            border.width: linkedId === root.account.userId ? 1 : 0
            border.color: Kirigami.Theme.textColor
        }
    }
}
