// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * Emoji (Unicode and custom) or stickers, by category or by search: the content of EmojiPicker's
 * popup and of a message's menu. Emits chosen() with what EmojiPickerModel.choose() gives; with
 * allowText, the search text can be chosen too, as a text reaction ({ emoji: text, text: true }).
 */
FocusScope {
    id: view

    required property Account account
    required property string roomId
    property bool roomPacks: true
    property bool stickers: false
    /** Reacting: what is typed in the search can be sent as it is. */
    property bool allowText: false

    signal chosen(var choice)

    implicitWidth: Kirigami.Units.gridUnit * 21
    implicitHeight: Kirigami.Units.gridUnit * 22

    /** Fresh for another use: the newest recent emoji, an empty search with the keyboard in it. */
    function reset() {
        pickerModel.reload()
        search.text = ""
        search.forceActiveFocus()
    }

    readonly property string typedText: search.text.trim()

    function chooseText() {
        if (view.allowText && view.typedText.length > 0) {
            view.chosen(pickerModel.chooseText(view.typedText))
        }
    }

    EmojiPickerModel {
        id: pickerModel
        account: view.account
        roomId: view.roomId
        roomPacks: view.roomPacks
        stickers: view.stickers
        filter: search.text
    }

    function choose(index) {
        const choice = pickerModel.choose(index)
        if (choice.emoji !== undefined || choice.mxc !== undefined) {
            view.chosen(choice)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Kirigami.Units.smallSpacing

        Kirigami.SearchField {
            id: search
            Layout.fillWidth: true
            placeholderText: view.stickers ? i18nc("@info:placeholder", "Search stickers…")
                           : view.allowText ? i18nc("@info:placeholder", "Search emoji, or type a reaction…")
                           : i18nc("@info:placeholder", "Search emoji…")
            // The first emoji found; with none, the text itself (when reacting).
            Keys.onReturnPressed: {
                if (grid.count > 0) {
                    view.choose(0)
                } else {
                    view.chooseText()
                }
            }
            Keys.onEnterPressed: Keys.returnPressed(event)
            Keys.onDownPressed: grid.forceActiveFocus()
        }

        // Reacting with the text typed, as it is.
        QQC2.ItemDelegate {
            Layout.fillWidth: true
            visible: view.allowText && view.typedText.length > 0
            icon.name: "format-text-bold"
            text: i18nc("@action:button react with a text", "React with “%1”", view.typedText)
            onClicked: view.chooseText()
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
            readonly property real cell: view.stickers ? Math.floor(width / 4) : Math.floor(width / 8)
            cellWidth: cell
            cellHeight: cell
            keyNavigationEnabled: true
            currentIndex: -1
            boundsBehavior: Flickable.StopAtBounds
            QQC2.ScrollBar.vertical: QQC2.ScrollBar {}
            Keys.onReturnPressed: view.choose(currentIndex)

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
                onClicked: view.choose(index)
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
                        anchors.margins: view.stickers ? 2 : grid.cell * 0.15
                        visible: cellButton.emoji.length === 0
                        source: visible ? cellButton.image : ""
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        sourceSize.width: view.stickers ? 256 : 64
                    }
                }
            }

            Kirigami.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.gridUnit * 2
                // Not while the typed text can be sent as a reaction: that's what is on offer then.
                visible: grid.count === 0 && !(view.allowText && view.typedText.length > 0)
                text: search.text.length > 0 ? i18nc("@info", "Nothing found")
                    : view.stickers ? i18nc("@info", "No sticker packs")
                    : i18nc("@info", "Nothing used yet")
                explanation: view.stickers && search.text.length === 0
                             ? i18nc("@info", "Sticker packs come from this room or the rooms you subscribed to in gomuks.") : ""
            }
        }
    }
}
