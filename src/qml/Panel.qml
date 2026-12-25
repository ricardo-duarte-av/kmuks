// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami

/**
 * A rounded surface on the window's backdrop. Its content isn't clipped to the corners (that
 * would take a layer each): it must have no background of its own, and keep Style.rowInset clear.
 */
Rectangle {
    id: panel

    /** Outlined in the accent colour: the one of several that is in use. */
    property bool selected: false

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false
    color: Kirigami.Theme.backgroundColor
    radius: Style.panelRadius

    // Over the content.
    Rectangle {
        anchors.fill: parent
        z: 100
        radius: panel.radius
        color: "transparent"
        border.width: panel.selected ? 2 : 1
        border.color: panel.selected ? Kirigami.Theme.highlightColor : Qt.alpha(Kirigami.Theme.textColor, 0.08)
    }
}
