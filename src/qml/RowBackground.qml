// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

/** The background of a row in a panel: rounded, tinted when selected, pressed or hovered. */
Rectangle {
    id: background

    required property T.AbstractButton control
    property bool selected: false

    radius: Style.rowRadius
    color: background.selected ? Qt.alpha(Kirigami.Theme.highlightColor, background.control.hovered ? 0.32 : 0.25)
         : background.control.down ? Qt.alpha(Kirigami.Theme.textColor, 0.12)
         : background.control.hovered ? Qt.alpha(Kirigami.Theme.textColor, 0.06)
         : "transparent"
    border.width: background.control.visualFocus ? 2 : 0
    border.color: Kirigami.Theme.focusColor
}
