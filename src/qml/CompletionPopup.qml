// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import pt.aguiarvieira.kmuks

/**
 * Completion above a composer: people (@), rooms (#), commands (/) and emoji (:). The composer
 * calls update() as its text or cursor change, and handleKey() first in its Keys.onPressed.
 */
QQC2.Popup {
    id: popup

    required property Item textArea
    required property CompletionModel model
    /** Someone was mentioned through completion (for m.mentions). */
    signal mentioned(string userId)

    property bool dismissed: false

    function update() {
        popup.model.update(textArea.text, textArea.cursorPosition)
        list.currentIndex = 0
    }

    function acceptCurrent() {
        const result = popup.model.accept(list.currentIndex)
        if (result.text === undefined) {
            return
        }
        textArea.remove(result.start, result.end)
        textArea.insert(result.start, result.text)
        if (result.userId) {
            popup.mentioned(result.userId)
        }
        popup.model.clear()
        textArea.forceActiveFocus()
    }

    /** Emoticons turned into emoji in this message, as { start, text }, to notice them undone. */
    property var replaced: []
    /** Emoticons whose emoji was undone: left alone for the rest of this message. */
    property var declined: []
    property int lastLength: 0
    property bool replacing: false

    /** Turns an emoticon (":)") ending at @p end into its emoji, if that is on (AppSettings). */
    function replaceEmoticon(end, typing) {
        if (!AppSettings.replaceEmoticons || popup.replacing) {
            return
        }
        popup.replacing = true
        const done = popup.model.replaceEmoticon(textArea.textDocument, end, typing, popup.declined)
        if (done.text) {
            popup.replaced = popup.replaced.concat([done])
        }
        popup.lastLength = textArea.length
        popup.replacing = false
    }

    /** The text changed: a character typed may complete an emoticon, undoing may bring one back. */
    function watchEmoticons() {
        if (popup.replacing) {
            return
        }
        const grown = textArea.length - popup.lastLength
        popup.lastLength = textArea.length
        if (textArea.length === 0) {
            // Sent, or started over. (Undoing past the start comes by here too: harmless.)
            popup.replaced = []
            popup.declined = []
        } else if (textArea.canRedo) {
            // Only undoing leaves something to redo.
            const back = popup.replaced.filter(r => textArea.getText(r.start, r.start + r.text.length) === r.text)
            popup.declined = popup.declined.concat(back.map(r => r.text))
        } else if (grown === 1) {
            popup.replaceEmoticon(textArea.cursorPosition, true)
        }
    }

    /** The message is about to be sent: its last word may be an emoticon too. */
    function finish() {
        popup.replaceEmoticon(textArea.text.replace(/\s+$/, "").length, false)
    }

    /** Returns true if the key was for the completion list. */
    function handleKey(event) {
        // A word was finished: also those that might have gone on (":p").
        if ((event.text === " " || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && textArea.selectionStart === textArea.selectionEnd) {
            popup.replaceEmoticon(textArea.cursorPosition, false)
        }
        // Tab never types a tab: it moves on to the next control. With Alt or Meta it is the window
        // switcher's, and not ours even if it gets here.
        const tab = event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab
        if (tab && (event.modifiers & (Qt.AltModifier | Qt.MetaModifier))) {
            event.accepted = true
            return true
        }
        if (tab && !(popup.showing && event.key === Qt.Key_Tab)) {
            const forward = event.key === Qt.Key_Tab
            const next = textArea.nextItemInFocusChain(forward)
            if (next) {
                next.forceActiveFocus(forward ? Qt.TabFocusReason : Qt.BacktabFocusReason)
            }
            event.accepted = true
            return true
        }
        // Not popup.visible: that stays true while it fades out.
        if (!popup.showing) {
            return false
        }
        if (event.key === Qt.Key_Down) {
            list.incrementCurrentIndex()
        } else if (event.key === Qt.Key_Up) {
            list.decrementCurrentIndex()
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Tab) {
            popup.acceptCurrent()
        } else if (event.key === Qt.Key_Escape) {
            popup.dismissed = true
        } else {
            return false
        }
        event.accepted = true
        return true
    }

    Connections {
        target: popup.textArea
        function onTextChanged() {
            popup.watchEmoticons()
            popup.dismissed = false
            popup.update()
        }
        function onCursorPositionChanged() {
            popup.update()
        }
    }

    parent: textArea
    y: -height - Kirigami.Units.smallSpacing
    width: Math.min(Kirigami.Units.gridUnit * 26, Math.max(textArea.width, Kirigami.Units.gridUnit * 14))
    height: Math.min(list.contentHeight, Kirigami.Units.gridUnit * 14) + topPadding + bottomPadding
    padding: Kirigami.Units.smallSpacing
    closePolicy: QQC2.Popup.NoAutoClose
    readonly property bool showing: popup.model.kind !== "" && list.count > 0 && !popup.dismissed && textArea.activeFocus
    visible: showing

    ListView {
        id: list
        anchors.fill: parent
        clip: true
        currentIndex: 0
        model: popup.model
        highlightMoveDuration: 0
        QQC2.ScrollBar.vertical: QQC2.ScrollBar {}

        delegate: QQC2.ItemDelegate {
            id: row
            required property int index
            required property string title
            required property string subtitle
            required property url image
            required property string emoji
            required property string userId

            width: ListView.view.width
            highlighted: ListView.isCurrentItem
            Accessible.name: title
            onClicked: {
                list.currentIndex = index
                popup.acceptCurrent()
            }

            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing

                Item {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                    visible: popup.model.kind !== "command" || row.image.toString().length > 0

                    QQC2.Label {
                        anchors.centerIn: parent
                        visible: row.emoji.length > 0
                        text: row.emoji
                        font.pixelSize: Kirigami.Units.iconSizes.smallMedium * 0.85
                    }
                    Image {
                        anchors.fill: parent
                        visible: row.emoji.length === 0 && popup.model.kind === "emoji"
                        source: visible ? row.image : ""
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                    }
                    RoundAvatar {
                        anchors.fill: parent
                        visible: popup.model.kind !== "emoji"
                        name: row.title.replace(/^[@#\/]/, "")
                        source: row.image
                    }
                }

                QQC2.Label {
                    text: row.title
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font.family: popup.model.kind === "command" ? "monospace" : Kirigami.Theme.defaultFont.family
                    Layout.maximumWidth: popup.width * 0.6
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: row.subtitle
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font: Style.smallFont
                    opacity: 0.6
                    horizontalAlignment: Text.AlignRight
                }
            }
        }
    }
}
