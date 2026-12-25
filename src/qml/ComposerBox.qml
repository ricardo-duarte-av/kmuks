// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

/** The rounded box at the bottom of a room or thread that holds the message being written. */
QQC2.Control {
    id: box

    /** The text is being typed into: outlined. */
    property bool focused: false

    readonly property real margin: Kirigami.Units.smallSpacing * 2
    // Each side by itself: the desktop style sets them one by one.
    topInset: 0
    leftInset: margin
    rightInset: margin
    bottomInset: margin
    topPadding: topInset + Kirigami.Units.smallSpacing
    leftPadding: leftInset + Kirigami.Units.smallSpacing
    rightPadding: rightInset + Kirigami.Units.smallSpacing
    bottomPadding: bottomInset + Kirigami.Units.smallSpacing

    background: Rectangle {
        radius: Style.panelRadius
        color: Style.mix(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.05)
        border.width: 1
        border.color: box.focused ? Kirigami.Theme.focusColor : Qt.alpha(Kirigami.Theme.textColor, 0.1)
    }
}
