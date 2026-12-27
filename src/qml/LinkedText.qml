// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/** Rich text (Account.richText's) to read and select, with working links and pills. */
TextEdit {
    id: root

    required property Account account
    property string html: ""

    text: Style.markPills(root.account, root.html)
    textFormat: TextEdit.RichText
    wrapMode: TextEdit.Wrap
    readOnly: true
    selectByMouse: true
    color: Kirigami.Theme.textColor
    selectedTextColor: Kirigami.Theme.highlightedTextColor
    selectionColor: Kirigami.Theme.highlightColor
    onLinkActivated: link => applicationWindow().openLink(link)

    Loader {
        z: -1
        active: Style.hasPills(root.html)
        sourceComponent: TextBackground {
            edit: root
            account: root.account
        }
    }
    HoverHandler {
        cursorShape: root.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.IBeamCursor
    }
}
