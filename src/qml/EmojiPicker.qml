// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * Emoji (Unicode and custom) or stickers, by category or by search, in a popup. Emits chosen() with
 * what EmojiPickerModel.choose() gives and closes. With allowText (reacting), the search text can
 * be chosen as it is.
 */
QQC2.Popup {
    id: picker

    required property Account account
    required property string roomId
    property bool roomPacks: true
    property bool stickers: false
    property bool allowText: false

    signal chosen(var choice)

    width: Kirigami.Units.gridUnit * 21
    height: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.smallSpacing
    modal: false
    focus: true
    closePolicy: QQC2.Popup.CloseOnEscape | QQC2.Popup.CloseOnPressOutside

    onOpened: pickerView.reset()

    contentItem: EmojiPickerView {
        id: pickerView
        account: picker.account
        roomId: picker.roomId
        roomPacks: picker.roomPacks
        stickers: picker.stickers
        allowText: picker.allowText
        focus: true
        onChosen: choice => {
            picker.chosen(choice)
            picker.close()
        }
    }
}
