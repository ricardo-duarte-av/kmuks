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
        columns: view.stickers ? 4 : 8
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
            // Reacting, what is typed is the reaction (pick an emoji found with the mouse or
            // arrows); otherwise the first emoji found.
            Keys.onReturnPressed: {
                if (view.allowText && view.typedText.length > 0) {
                    view.chooseText()
                } else if (pickerModel.itemCount() > 0) {
                    view.choose(0)
                }
            }
            Keys.onEnterPressed: Keys.returnPressed(event)
            Keys.onDownPressed: {
                grid.current = 0
                grid.forceActiveFocus()
            }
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
                checked: grid.shownCategory === index
                onClicked: grid.jumpTo(index)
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

        // Everything, by category (a header line, then lines of items): the buttons above jump.
        ListView {
            id: grid
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: pickerModel
            boundsBehavior: Flickable.StopAtBounds
            reuseItems: true
            QQC2.ScrollBar.vertical: QQC2.ScrollBar {
                id: gridBar
            }
            // Items beside the scroll bar, not under it.
            readonly property real cellsWidth: width - gridBar.width
            readonly property real cell: Math.floor(cellsWidth / pickerModel.columns)
            /** The item chosen with the keys (-1: none). */
            property int current: -1
            /** The category at the top, for its button. */
            property int shownCategory: -1
            function updateShown() {
                const line = indexAt(0, contentY + 1)
                if (line >= 0) {
                    shownCategory = pickerModel.categoryOfLine(line)
                }
            }
            onContentYChanged: updateShown()
            onCountChanged: {
                current = -1
                positionViewAtBeginning()
                Qt.callLater(updateShown)
            }
            function jumpTo(category) {
                const line = pickerModel.headerLine(category)
                if (line >= 0) {
                    positionViewAtIndex(line, ListView.Beginning)
                    shownCategory = category
                }
            }
            function step(dx, dy) {
                current = pickerModel.move(current, dx, dy)
                if (current >= 0) {
                    positionViewAtIndex(pickerModel.lineOfItem(current), ListView.Contain)
                }
            }
            Keys.onLeftPressed: step(-1, 0)
            Keys.onRightPressed: step(1, 0)
            Keys.onDownPressed: step(0, 1)
            Keys.onUpPressed: {
                if (pickerModel.lineOfItem(current) <= 1) {
                    current = -1
                    search.forceActiveFocus()
                } else {
                    step(0, -1)
                }
            }
            Keys.onReturnPressed: view.choose(current)
            Keys.onEnterPressed: view.choose(current)

            delegate: Item {
                id: line
                required property string header
                required property var cells
                width: grid.cellsWidth
                height: header.length > 0 ? headerLabel.implicitHeight + Kirigami.Units.smallSpacing * 2 : grid.cell

                Kirigami.Heading {
                    id: headerLabel
                    visible: line.header.length > 0
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.leftMargin: Kirigami.Units.smallSpacing
                    level: 5
                    text: line.header
                    elide: Text.ElideRight
                    opacity: 0.7
                }
                Row {
                    visible: line.header.length === 0
                    Repeater {
                        model: line.cells
                        delegate: QQC2.ToolButton {
                            id: cellButton
                            required property var modelData
                            width: grid.cell
                            height: grid.cell
                            readonly property bool current: grid.activeFocus && grid.current === modelData.index
                            highlighted: current
                            onClicked: view.choose(modelData.index)
                            Accessible.name: modelData.emoji.length > 0 ? modelData.name : ":" + modelData.shortcode + ":"
                            QQC2.ToolTip.text: modelData.emoji.length > 0 ? modelData.name
                                             : (modelData.shortcode.length > 0 ? ":" + modelData.shortcode + ":" : modelData.name)
                            QQC2.ToolTip.visible: hovered
                            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                            contentItem: Item {
                                // The one the arrow keys are on.
                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: -2
                                    visible: cellButton.current
                                    radius: Kirigami.Units.cornerRadius
                                    color: Qt.alpha(Kirigami.Theme.highlightColor, 0.25)
                                    border.color: Kirigami.Theme.highlightColor
                                    border.width: 2
                                }
                                QQC2.Label {
                                    anchors.centerIn: parent
                                    visible: cellButton.modelData.emoji.length > 0
                                    text: cellButton.modelData.emoji
                                    font.pixelSize: grid.cell * 0.55
                                }
                                Image {
                                    anchors.fill: parent
                                    anchors.margins: view.stickers ? 2 : grid.cell * 0.15
                                    visible: cellButton.modelData.emoji.length === 0
                                    source: visible ? cellButton.modelData.image : ""
                                    fillMode: Image.PreserveAspectFit
                                    asynchronous: true
                                    sourceSize.width: view.stickers ? 256 : 64
                                }
                            }
                        }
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
                    : i18nc("@info", "Nothing to pick")
                explanation: view.stickers && search.text.length === 0
                             ? i18nc("@info", "Sticker packs come from this room or the rooms you subscribed to in gomuks.") : ""
            }
        }
    }
}
