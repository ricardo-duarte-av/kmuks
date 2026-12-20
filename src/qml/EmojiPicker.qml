// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * Emoji (Unicode and custom) or stickers, by category or by search. Emits chosen() with what
 * EmojiPickerModel.choose() gives and closes.
 */
QQC2.Popup {
    id: picker

    required property Account account
    required property string roomId
    property bool roomPacks: true
    property bool stickers: false

    signal chosen(var choice)

    width: Kirigami.Units.gridUnit * 21
    height: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.smallSpacing
    modal: false
    focus: true
    closePolicy: QQC2.Popup.CloseOnEscape | QQC2.Popup.CloseOnPressOutside

    onOpened: {
        pickerModel.reload()
        search.text = ""
        search.forceActiveFocus()
    }

    EmojiPickerModel {
        id: pickerModel
        account: picker.account
        roomId: picker.roomId
        roomPacks: picker.roomPacks
        stickers: picker.stickers
        filter: search.text
    }

    function choose(index) {
        const choice = pickerModel.choose(index)
        if (choice.emoji !== undefined || choice.mxc !== undefined) {
            picker.chosen(choice)
            picker.close()
        }
    }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        Kirigami.SearchField {
            id: search
            Layout.fillWidth: true
            placeholderText: picker.stickers ? i18nc("@info:placeholder", "Search stickers…") : i18nc("@info:placeholder", "Search emoji…")
            Keys.onReturnPressed: if (grid.count > 0) picker.choose(0)
            Keys.onDownPressed: grid.forceActiveFocus()
        }

        // Categories (and packs), as icons.
        ListView {
            id: tabs
            Layout.fillWidth: true
            // Room below the buttons for the scroll bar, which would cover them otherwise.
            Layout.preferredHeight: Kirigami.Units.iconSizes.medium + Kirigami.Units.smallSpacing
                                    + (tabsBar.visible ? tabsBar.height + 2 : 0)
            visible: search.text.length === 0 && count > 1
            orientation: ListView.Horizontal
            clip: true
            spacing: 2
            model: pickerModel.categories
            boundsBehavior: Flickable.StopAtBounds
            // The wheel scrolls the row sideways (from a layer over it: the list takes the wheel
            // for itself, vertically, otherwise).
            Item {
                parent: tabs
                anchors.fill: parent
                z: 1
                WheelHandler {
                    target: null
                    acceptedDevices: PointerDevice.AllDevices
                    onWheel: event => {
                        const delta = event.angleDelta.y !== 0 ? event.angleDelta.y : event.angleDelta.x
                        tabs.contentX = Math.max(0, Math.min(tabs.contentWidth - tabs.width, tabs.contentX - delta))
                        event.accepted = true
                    }
                }
            }
            QQC2.ScrollBar.horizontal: QQC2.ScrollBar {
                id: tabsBar
                policy: QQC2.ScrollBar.AsNeeded
            }
            delegate: QQC2.ToolButton {
                required property int index
                required property var modelData
                width: height
                height: Kirigami.Units.iconSizes.medium + Kirigami.Units.smallSpacing
                checkable: true
                checked: pickerModel.category === index
                onClicked: pickerModel.category = index
                Accessible.name: modelData.name
                QQC2.ToolTip.text: modelData.name
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                contentItem: Item {
                    QQC2.Label {
                        anchors.centerIn: parent
                        visible: modelData.emoji.length > 0
                        text: modelData.emoji
                        font.pixelSize: Kirigami.Units.iconSizes.small
                    }
                    Image {
                        anchors.fill: parent
                        anchors.margins: 2
                        visible: modelData.emoji.length === 0
                        source: visible ? modelData.image : ""
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                    }
                }
            }
        }

        Kirigami.Heading {
            Layout.fillWidth: true
            level: 5
            text: search.text.length > 0 ? i18nc("@title", "Search results")
                                         : (pickerModel.categories[pickerModel.category] ? pickerModel.categories[pickerModel.category].name : "")
            elide: Text.ElideRight
            opacity: 0.7
        }

        GridView {
            id: grid
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: pickerModel
            readonly property real cell: picker.stickers ? Math.floor(width / 4) : Math.floor(width / 8)
            cellWidth: cell
            cellHeight: cell
            keyNavigationEnabled: true
            currentIndex: -1
            boundsBehavior: Flickable.StopAtBounds
            QQC2.ScrollBar.vertical: QQC2.ScrollBar {}
            Keys.onReturnPressed: picker.choose(currentIndex)

            delegate: QQC2.ToolButton {
                id: cellButton
                required property int index
                required property string emoji
                required property url image
                required property string shortcode
                required property string name
                width: grid.cellWidth
                height: grid.cellHeight
                highlighted: GridView.isCurrentItem
                onClicked: picker.choose(index)
                Accessible.name: emoji.length > 0 ? name : ":" + shortcode + ":"
                QQC2.ToolTip.text: emoji.length > 0 ? name : (shortcode.length > 0 ? ":" + shortcode + ":" : name)
                QQC2.ToolTip.visible: hovered
                QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                contentItem: Item {
                    QQC2.Label {
                        anchors.centerIn: parent
                        visible: cellButton.emoji.length > 0
                        text: cellButton.emoji
                        font.pixelSize: grid.cell * 0.55
                    }
                    Image {
                        anchors.fill: parent
                        anchors.margins: picker.stickers ? 2 : grid.cell * 0.15
                        visible: cellButton.emoji.length === 0
                        source: visible ? cellButton.image : ""
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        sourceSize.width: picker.stickers ? 256 : 64
                    }
                }
            }

            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 2
                visible: grid.count === 0
                text: search.text.length > 0 ? i18nc("@info", "Nothing found")
                    : picker.stickers ? i18nc("@info", "No sticker packs")
                    : i18nc("@info", "Nothing used yet")
                explanation: picker.stickers && search.text.length === 0
                             ? i18nc("@info", "Sticker packs come from this room or the rooms you subscribed to in gomuks.") : ""
            }
        }
    }
}
