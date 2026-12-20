// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import pt.aguiarvieira.kmuks

/**
 * The top-level spaces, to put in order by dragging (or Alt+Up/Down); the new order is sent
 * only on saving, and only for the spaces whose place needs it.
 */
Kirigami.Dialog {
    id: dialog

    required property SpaceListModel spaces
    /** Whether the order here differs from the one it opened with. */
    property bool changed: false

    title: i18nc("@title:window", "Order Spaces")
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: 0
    standardButtons: Kirigami.Dialog.Cancel
    customFooterActions: Kirigami.Action {
        text: i18nc("@action:button", "Save Order")
        icon.name: "document-save"
        enabled: dialog.changed
        onTriggered: {
            const ids = []
            for (let i = 0; i < order.count; ++i) {
                ids.push(order.get(i).spaceId)
            }
            dialog.spaces.setSpaceOrder(ids)
            dialog.close()
        }
    }

    onOpened: {
        order.clear()
        for (const space of dialog.spaces.topLevelSpaces()) {
            order.append({ spaceId: space.id, name: space.name, avatar: space.avatar.toString() })
        }
        dialog.changed = false
        list.currentIndex = 0
        list.forceActiveFocus()
    }

    ListModel {
        id: order
    }

    function move(from, to) {
        if (from === to || to < 0 || to >= order.count) {
            return
        }
        order.move(from, to, 1)
        list.currentIndex = to
        dialog.changed = true
    }

    ListView {
        id: list
        implicitHeight: contentHeight
        clip: true
        model: order
        keyNavigationEnabled: true
        reuseItems: false
        moveDisplaced: Transition {
            YAnimator {
                duration: Kirigami.Units.longDuration
                easing.type: Easing.InOutQuad
            }
        }
        Keys.onPressed: event => {
            if (event.modifiers & Qt.AltModifier) {
                if (event.key === Qt.Key_Up) {
                    dialog.move(currentIndex, currentIndex - 1)
                    event.accepted = true
                } else if (event.key === Qt.Key_Down) {
                    dialog.move(currentIndex, currentIndex + 1)
                    event.accepted = true
                }
            }
        }

        delegate: QQC2.ItemDelegate {
            id: row
            required property int index
            required property string spaceId
            required property string name
            required property string avatar
            width: ListView.view.width
            highlighted: ListView.isCurrentItem
            onClicked: list.currentIndex = index
            Accessible.name: name

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                Kirigami.ListItemDragHandle {
                    listItem: row
                    listView: list
                    onMoveRequested: (oldIndex, newIndex) => dialog.move(oldIndex, newIndex)
                }
                Components.Avatar {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                    name: row.name
                    source: row.avatar
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: row.name
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                }
                QQC2.ToolButton {
                    icon.name: "go-top"
                    text: i18nc("@action:button", "Move to Top")
                    display: QQC2.AbstractButton.IconOnly
                    enabled: row.index > 0
                    onClicked: dialog.move(row.index, 0)
                    QQC2.ToolTip.text: text
                    QQC2.ToolTip.visible: hovered
                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                }
                QQC2.ToolButton {
                    icon.name: "go-up"
                    text: i18nc("@action:button", "Move Up")
                    display: QQC2.AbstractButton.IconOnly
                    enabled: row.index > 0
                    onClicked: dialog.move(row.index, row.index - 1)
                }
                QQC2.ToolButton {
                    icon.name: "go-down"
                    text: i18nc("@action:button", "Move Down")
                    display: QQC2.AbstractButton.IconOnly
                    enabled: row.index < order.count - 1
                    onClicked: dialog.move(row.index, row.index + 1)
                }
            }
        }
    }
}
