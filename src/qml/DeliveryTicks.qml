// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * How far the user's own message got in a bridged room: one tick when the network has it, two when
 * it reached someone. Shown beside the message's time.
 */
Row {
    id: ticks

    /** TimelineModel's bridgeDelivery. A failure has no ticks: it is spelled out under the message. */
    required property string delivery
    readonly property bool shown: delivered || delivery === "sent"
    readonly property bool delivered: delivery === "delivered"
    readonly property int tickSize: Math.round(Kirigami.Units.iconSizes.small * 0.75)
    readonly property string description: delivered ? i18nc("@info:tooltip a message in a bridged room", "Delivered")
                                                    : i18nc("@info:tooltip a message in a bridged room", "Sent to the network")

    visible: shown
    // The two ticks overlap into the usual double one.
    spacing: -Math.round(tickSize * 0.65)
    opacity: 0.7

    Repeater {
        model: ticks.delivered ? 2 : 1
        delegate: Kirigami.Icon {
            width: ticks.tickSize
            height: width
            source: "checkmark"
            color: Kirigami.Theme.textColor
            isMask: true
        }
    }
    HoverHandler {
        id: ticksHover
    }
    QQC2.ToolTip.visible: ticksHover.hovered
    QQC2.ToolTip.text: description
    Accessible.role: Accessible.StaticText
    Accessible.name: description
}
