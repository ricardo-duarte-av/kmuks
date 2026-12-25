// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

/** Sends what is in the composer: in the accent colour once there is something to send. */
QQC2.AbstractButton {
    id: button

    text: i18nc("@action:button", "Send")
    implicitWidth: Kirigami.Units.gridUnit * 1.75
    implicitHeight: implicitWidth
    padding: Math.round((width - Kirigami.Units.iconSizes.small) / 2)
    hoverEnabled: true

    QQC2.ToolTip.text: text
    QQC2.ToolTip.visible: hovered
    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

    background: Rectangle {
        radius: Style.rowRadius
        color: button.enabled ? Style.mix(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, button.down ? 0.2 : button.hovered ? 0.1 : 0)
                              : "transparent"
        border.width: button.visualFocus ? 2 : 0
        border.color: Kirigami.Theme.textColor
    }
    contentItem: Kirigami.Icon {
        source: "document-send"
        isMask: true
        color: button.enabled ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.disabledTextColor
    }
}
