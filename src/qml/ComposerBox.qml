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
    /** Who is typing: in a pill that comes up from behind the box, and drops back when empty. */
    property string typingText: ""
    /** The room the pill takes over the box: kept free under the newest message. */
    readonly property real typingSpace: pill.height + Kirigami.Units.smallSpacing * 2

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
        // The box glows: light all around its outline, no further than the panel's edge, and a wider
        // one rising from its top, narrower than the box so that it is gone before the corners.
        Item {
            anchors.fill: parent
            opacity: box.attached ? 1 : 0
            visible: opacity > 0
            Behavior on opacity {
                NumberAnimation { duration: Kirigami.Units.longDuration }
            }
            RectangularShadow {
                readonly property real reach: Kirigami.Units.gridUnit * 1.5
                x: reach
                width: parent.width - reach * 2
                height: Math.max(1, parent.height - reach)
                radius: surface.radius
                blur: reach
                color: Qt.alpha(Kirigami.Theme.highlightColor, 0.45)
            }
            RectangularShadow {
                anchors.fill: parent
                radius: surface.radius
                blur: box.margin * 1.5
                color: Qt.alpha(Kirigami.Theme.highlightColor, 0.75)
            }
        }
        // Placed from the box's top edge, so it goes along when the box grows (a reply, more lines).
        Rectangle {
            id: pill
            readonly property bool shown: box.typingText.length > 0
            /** 0 behind the box, 1 above it. */
            property real rise: shown ? 1 : 0
            Behavior on rise {
                NumberAnimation {
                    duration: Kirigami.Units.longDuration
                    easing.type: pill.shown ? Easing.OutCubic : Easing.InCubic
                }
            }
            x: Kirigami.Units.largeSpacing
            y: -rise * (height + Kirigami.Units.smallSpacing) + (1 - rise) * Kirigami.Units.smallSpacing
            // Clear of the scroll-to-bottom button.
            width: Math.min(pillLabel.implicitWidth + Kirigami.Units.largeSpacing * 2,
                            parent.width - x - Kirigami.Units.gridUnit * 4)
            height: Math.ceil(pillMetrics.height) + Kirigami.Units.smallSpacing * 2
            radius: height / 2
            opacity: rise
            visible: rise > 0
            color: Style.mix(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.08)
            border.width: 1
            border.color: Qt.alpha(Kirigami.Theme.textColor, 0.12)

            FontMetrics {
                id: pillMetrics
                font: Style.smallFont
            }
            QQC2.Label {
                id: pillLabel
                anchors.fill: parent
                anchors.leftMargin: Kirigami.Units.largeSpacing
                anchors.rightMargin: Kirigami.Units.largeSpacing
                verticalAlignment: Text.AlignVCenter
                textFormat: Text.PlainText
                font: Style.smallFont
                elide: Text.ElideRight
                // Still says who it was while it drops away.
                Binding on text {
                    when: pill.shown
                    value: box.typingText
                    restoreMode: Binding.RestoreNone
                }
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
