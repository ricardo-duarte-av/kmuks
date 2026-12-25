// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

/** A scroll bar that is only its handle: the desktop style's comes with a groove and a line. */
T.ScrollBar {
    id: bar

    // On its own (not attached yet) it would start out horizontal.
    orientation: Qt.Vertical
    z: 1
    implicitWidth: Kirigami.Units.smallSpacing * 2 + (hovered || pressed ? 4 : 0)
    padding: 2
    minimumSize: height > 0 ? Math.min(1, Kirigami.Units.gridUnit * 1.5 / height) : 0
    hoverEnabled: true
    visible: size < 1 && policy !== T.ScrollBar.AlwaysOff

    contentItem: Rectangle {
        radius: Math.min(width, height) / 2
        color: bar.pressed ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
        opacity: bar.pressed ? 1 : bar.hovered ? 0.5 : 0.25
    }
}
