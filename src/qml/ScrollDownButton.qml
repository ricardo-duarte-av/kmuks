// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

/**
 * Floats over the end of a timeline scrolled away from it: back to the newest message, and
 * following new ones again. The @p list has stickToBottom and scrollToBottom().
 */
QQC2.RoundButton {
    id: button

    required property ListView list

    readonly property bool wanted: !list.stickToBottom && list.count > 0

    anchors.right: parent.right
    anchors.bottom: parent.bottom
    anchors.rightMargin: Kirigami.Units.largeSpacing * 2
    anchors.bottomMargin: Kirigami.Units.largeSpacing
    z: 2
    implicitWidth: Kirigami.Units.gridUnit * 2.25
    implicitHeight: implicitWidth
    padding: Math.round((width - Kirigami.Units.iconSizes.smallMedium) / 2)
    // Clicking it leaves the cursor in the message box.
    focusPolicy: Qt.TabFocus
    hoverEnabled: true

    text: i18nc("@action:button", "Scroll to the Newest Message")
    QQC2.ToolTip.text: text
    QQC2.ToolTip.visible: hovered
    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
    Accessible.name: text

    enabled: wanted
    visible: opacity > 0
    opacity: wanted ? 1 : 0
    scale: wanted ? 1 : 0.8
    Behavior on opacity {
        NumberAnimation { duration: Kirigami.Units.shortDuration }
    }
    Behavior on scale {
        NumberAnimation { duration: Kirigami.Units.shortDuration }
    }

    onClicked: {
        // A flick still going would carry the view away again.
        list.cancelFlick()
        list.scrollToBottom()
    }

    background: Kirigami.ShadowedRectangle {
        radius: height / 2
        color: Style.mix(Kirigami.Theme.backgroundColor, button.hovered || button.down ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor,
                         button.down ? 0.35 : button.hovered ? 0.2 : 0.05)
        border.width: button.visualFocus ? 2 : 1
        border.color: button.visualFocus ? Kirigami.Theme.focusColor : Qt.alpha(Kirigami.Theme.textColor, 0.15)
        shadow.size: Kirigami.Units.largeSpacing
        shadow.yOffset: 2
        shadow.color: Qt.rgba(0, 0, 0, 0.3)
    }
    contentItem: Kirigami.Icon {
        source: "go-down"
        isMask: true
        color: Kirigami.Theme.textColor
    }
}
