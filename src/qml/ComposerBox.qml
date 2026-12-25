// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Effects
import org.kde.kirigami as Kirigami

/** The rounded box at the bottom of a room or thread that holds the message being written. */
QQC2.Control {
    id: box

    /** The text is being typed into: outlined. */
    property bool focused: false
    /** The timeline above is at its newest message and follows new ones: a glow over the box says so. */
    property bool attached: false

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

    background: Item {
        // Only what rises above the box, and no wider than the panel.
        Item {
            x: -box.leftInset
            y: -height
            width: box.width
            height: Kirigami.Units.gridUnit * 2
            clip: true
            opacity: box.attached ? 1 : 0
            visible: opacity > 0
            Behavior on opacity {
                NumberAnimation { duration: Kirigami.Units.longDuration }
            }
            RectangularShadow {
                x: box.leftInset
                y: parent.height
                width: surface.width
                height: surface.height
                radius: surface.radius
                blur: Kirigami.Units.gridUnit * 1.5
                color: Qt.alpha(Kirigami.Theme.highlightColor, 0.7)
            }
        }
        Rectangle {
            id: surface
            anchors.fill: parent
            radius: Style.panelRadius
            color: Style.mix(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.05)
            border.width: 1
            border.color: box.focused ? Kirigami.Theme.focusColor : Qt.alpha(Kirigami.Theme.textColor, 0.1)
        }
    }
}
