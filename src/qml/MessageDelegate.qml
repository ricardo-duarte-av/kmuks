// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import pt.aguiarvieira.kmuks

QQC2.Control {
    id: root

    required property Account account
    required property TimelineModel timeline

    required property int index
    required property string eventId
    required property string sender
    required property string senderName
    required property url senderAvatar
    required property int senderColor
    required property bool isOwn
    required property string kind
    required property string text
    required property string plainText
    required property bool bigEmoji
    required property bool edited
    required property bool redacted
    required property bool viewingRedacted
    required property string redactionInfo
    required property string timeText
    required property var timestamp
    required property bool showHeader
    required property string dayLabel
    required property url mediaUrl
    required property int mediaWidth
    required property int mediaHeight
    required property string fileName
    required property string fileSize
    required property var reactions
    required property string replyToEventId
    required property string replySenderName
    required property string replyText
    required property string sendState
    required property string sendError
    required property string bridgeDelivery
    required property string bridgeError
    required property string localId
    required property string decryptionError
    required property string mediaMxc
    required property bool mediaEncrypted
    required property url thumbnailUrl
    required property url blurhashUrl
    required property string duration
    required property var gallery
    required property bool isVoice
    required property var waveform
    required property bool isGif
    required property var poll
    required property var location
    required property var previews
    /** Sent under another profile (senderName, senderAvatar): the account that sent it. */
    required property string viaSender
    required property string accountName
    required property int accountColor
    /** Who sent it, on one line (see fullSenderName). */
    readonly property string fullSenderName: viaSender.length > 0
        ? i18nc("@info a message sent under another profile: its name, the sending account", "%1 via %2", senderName, viaSender) : senderName
    /** Whether the reader has revealed this message's spoilers. */
    property bool spoilersShown: false
    /** Whether the reader asked for this message's hidden media (spoilers, or previews turned off). */
    property bool mediaShown: false
    onEventIdChanged: {
        spoilersShown = false
        mediaShown = false
    }
    required property string mediaWarning
    required property string mediaWarningText
    readonly property bool showsPreviews: timeline.prefs.show_media_previews !== false

    /** What to say over hidden media: the sender's reason, or the kind of warning. */
    function warningLabel(warning, reason) {
        return reason.length > 0 ? reason
             : warning === "nsfw" ? i18nc("@info hidden picture or video", "Not safe for work")
             : warning === "graphic" ? i18nc("@info hidden picture or video", "Graphic content")
             : warning === "medical" ? i18nc("@info hidden picture or video", "Medical content")
             : warning.length > 0 ? i18nc("@info hidden picture or video", "Spoiler")
             : ""
    }

    required property bool canEdit
    required property var readBy
    required property string threadRoot
    required property string threadRootText
    required property int threadReplies
    required property var buttons
    required property bool unreadMarker

    signal replyRequested(string eventId, string senderName, string text)
    signal editRequested(string eventId)
    /** The full emoji picker, to react to this message. */
    signal reactionPickerRequested(string eventId, Item anchor)

    Component {
        id: editHistory
        EditHistoryDialog {}
    }

    /** What pressing an MSC4604 button does: open, copy, or run its command (asking for parameters). */
    function pressButton(button) {
        if (button.action === "link") {
            applicationWindow().openLink(button.target)
        } else if (button.action === "copy") {
            copyHelper.text = button.target
            copyHelper.selectAll()
            copyHelper.copy()
            applicationWindow().showPassiveNotification(i18nc("@info", "Copied"))
        } else if (button.action === "command") {
            if (button.parameters.length > 0) {
                const dialog = Qt.createComponent("ButtonParametersDialog.qml").createObject(applicationWindow().overlay, {
                    button: button
                })
                dialog.accepted.connect(() => root.timeline.pressButton(root.eventId, button.id, dialog.values()))
                dialog.open()
            } else {
                root.timeline.pressButton(root.eventId, button.id, {})
            }
        }
    }

    TextEdit {
        id: copyHelper
        visible: false
    }
    /** Open the thread rooted at @p rootEventId. */
    signal threadRequested(string rootEventId)
    /** The sender's name or picture was clicked. */
    signal userRequested(string userId, string displayName, url avatar)
    /** Opens a window with this event's JSON. */
    function viewSource() {
        const component = Qt.createComponent("pt.aguiarvieira.kmuks", "EventSourceWindow")
        if (component.status !== Component.Ready) {
            console.warn(component.errorString())
            return
        }
        const window = component.createObject(null, { account: root.account, roomId: root.timeline.roomId, eventId: root.eventId,
                                                      transientParent: root.Window.window })
        window.closing.connect(() => Qt.callLater(() => window.destroy()))
        window.show()
    }

    /** Outside the room's timeline (pinned messages): clicking asks for the messages around it. */
    property bool offerContext: false
    signal contextRequested(string eventId)
    TapHandler {
        enabled: root.offerContext
        onTapped: root.contextRequested(root.eventId)
    }

    /** Their name was clicked: mention them in the composer. */
    signal mentionRequested(string userId, string displayName)

    /** The small font, in monospace: hidden events are event types. */
    readonly property font hiddenFont: Qt.font({ family: "monospace", pointSize: Math.max(6, Kirigami.Theme.defaultFont.pointSize * 0.8) })
    /** One centred line: state changes, and hidden events (gomuks' show_hidden_events). */
    readonly property bool isState: kind === "state" || kind === "hidden"
    readonly property bool isMedia: kind === "image" || kind === "sticker"
    readonly property bool isAttachment: kind === "file"
    readonly property real avatarSize: Math.round(Kirigami.Units.iconSizes.medium * AppSettings.avatarScale / 100)

    /** Messages in bubbles, the user's own at the right (AppSettings.messageStyle). */
    readonly property bool bubbles: AppSettings.messageStyle === "bubbles" && !isState
    readonly property bool ownSide: bubbles && isOwn
    /** Stickers and big emoji go without one. */
    readonly property bool hasBubble: bubbles && kind !== "sticker" && !bigEmoji
    readonly property real bubblePadding: hasBubble ? Kirigami.Units.largeSpacing : 0
    /** The widest a message's content may be. */
    readonly property real contentMaxWidth: {
        const column = root.availableWidth - root.receiptsWidth
                     - (root.ownSide ? 0 : root.avatarSize + Kirigami.Units.largeSpacing)
        if (!root.bubbles) {
            return Math.max(0, column)
        }
        // Most of the row, all of it when that is little, and never lines too long to read.
        const bubble = Math.min(column, Math.max(column * 0.8, Kirigami.Units.gridUnit * 18), Kirigami.Units.gridUnit * 42)
        return Math.max(0, bubble - root.bubblePadding * 2)
    }
    /** What a card (a poll, a file) of at most @p width asks for: in a bubble, all it may have. */
    function cardWidth(width) {
        return root.bubbles ? Math.min(width, root.contentMaxWidth) : -1
    }
    /** A Flow's width with everything in one row: its own depends on the width it is given. */
    function rowWidth(flow) {
        let width = 0
        for (const child of flow.children) {
            if (child.visible && child.implicitWidth > 0) {
                width += child.implicitWidth + flow.spacing
            }
        }
        return Math.ceil(width)
    }

    topPadding: isState ? 2 : showHeader ? Math.round(Kirigami.Units.largeSpacing * 1.5) : 1
    bottomPadding: isState ? 2 : 1
    leftPadding: Kirigami.Units.largeSpacing
    rightPadding: Kirigami.Units.largeSpacing

    hoverEnabled: true
    background: Item {
        Rectangle {
            readonly property bool flashing: root.ListView.view && root.ListView.view.flashEventId === root.eventId && root.eventId.length > 0
            anchors.fill: parent
            anchors.leftMargin: Style.rowInset
            anchors.rightMargin: Style.rowInset
            // Around the message only, not the day above it.
            anchors.topMargin: messageRow.visible ? root.contentItem.y + messageRow.y - 1 : 0
            radius: Style.rowRadius
            color: flashing ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
            opacity: flashing ? 0.3 : (root.hovered && !root.isState && !root.bubbles ? 0.05 : 0)
            Behavior on opacity {
                NumberAnimation {
                    duration: Kirigami.Units.longDuration
                }
            }
        }
        Rectangle {
            visible: root.hasBubble
            x: root.contentItem.x + messageRow.x + contentColumn.x - root.bubblePadding
            y: root.contentItem.y + messageRow.y + contentColumn.y - root.bubblePadding
            width: contentColumn.width + root.bubblePadding * 2
            height: contentColumn.height + root.bubblePadding * 2
            radius: Style.panelRadius
            color: root.isOwn ? Style.mix(Kirigami.Theme.backgroundColor, Kirigami.Theme.highlightColor, 0.22)
                              : Style.mix(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.07)
        }
    }

    /**
     * Quoted text (blockquote) as tables of one cell, with room for the box and the bar drawn
     * behind them (TextBackground): Qt's rich text only indents quotes. The text is still selected
     * along with the rest.
     */
    readonly property int quoteIndent: Kirigami.Units.largeSpacing + 5
    function markQuotes(html) {
        const text = Kirigami.Theme.textColor
        const rgba = alpha => "rgba(%1,%2,%3,%4)".arg(Math.round(text.r * 255)).arg(Math.round(text.g * 255)).arg(Math.round(text.b * 255)).arg(alpha)
        const opening = "<table cellspacing=\"0\" cellpadding=\"0\" style=\"margin-top: 4px; margin-bottom: 4px\"><tr><td style=\"color: "
                      + rgba(0.8) + "; padding-top: 4px; padding-bottom: 4px; padding-left: " + root.quoteIndent
                      + "px; padding-right: " + Kirigami.Units.largeSpacing + "px\">"
        const parts = html.split(/(<\/?blockquote[^>]*>)/)
        let depth = 0
        // Right after an edge of a quote.
        let atEdge = false
        for (let i = 0; i < parts.length; ++i) {
            if (parts[i].startsWith("<blockquote")) {
                ++depth
                atEdge = true
                parts[i] = opening
            } else if (parts[i].startsWith("</blockquote")) {
                --depth
                atEdge = true
                parts[i] = "</td></tr></table>"
            } else {
                // Paragraphs apart from each other, not from the edges.
                parts[i] = parts[i].replace(/<p>/g, () => {
                    if (depth === 0 && !atEdge) {
                        return "<p>"
                    }
                    const top = !atEdge ? 8 : depth === 0 ? 2 : 0
                    atEdge = false
                    return "<p style=\"margin-top: " + top + "px; margin-bottom: 0px\">"
                })
            }
        }
        return parts.join("")
    }

    readonly property bool hasPills: Style.hasPills(root.text)

    /**
     * gomuks' spoilers (span.hicli-spoiler) as links that reveal them, in the colour of their
     * background until then; the reason (span.spoiler-reason) small and grey.
     */
    function markSpoilers(html, shown) {
        const grey = Kirigami.Theme.disabledTextColor
        const opening = '<span class="hicli-spoiler"'
        let out = ""
        let at = 0
        for (let start = html.indexOf(opening); start >= 0; start = html.indexOf(opening, at)) {
            out += html.substring(at, start)
            const tagEnd = html.indexOf(">", start)
            // The closing tag that matches this span, past any spans inside it.
            let depth = 1
            let pos = tagEnd + 1
            let close = -1
            while (depth > 0) {
                const nextOpen = html.indexOf("<span", pos)
                const nextClose = html.indexOf("</span>", pos)
                if (nextClose < 0) {
                    break
                }
                if (nextOpen >= 0 && nextOpen < nextClose) {
                    ++depth
                    pos = nextOpen + 5
                } else if (--depth === 0) {
                    close = nextClose
                } else {
                    pos = nextClose + 7
                }
            }
            if (close < 0) {
                return html
            }
            const inner = html.substring(tagEnd + 1, close)
            out += shown ? '<span style="background-color: ' + Kirigami.Theme.alternateBackgroundColor + '">' + inner + "</span>"
                         : '<a href="kmuks:spoiler" style="text-decoration: none; background-color: ' + grey + "; color: " + grey + '">'
                           + inner.replace(/<[^>]*>/g, "") + "</a>"
            at = close + 7
        }
        out += html.substring(at)
        return out.replace(/<span class="spoiler-reason">/g, '<span style="color: ' + grey + '; font-size: small">')
    }

    /** Every version of an edited message. */
    function openEditHistory() {
        const dialog = editHistory.createObject(root.QQC2.Overlay.overlay, {
            account: root.account,
            roomId: root.timeline.roomId,
            eventId: root.eventId,
            original: root.timeline.originalText(root.eventId)
        })
        dialog.closed.connect(dialog.destroy)
        dialog.open()
    }

    function copyText() {
        clipboardHelper.text = root.plainText
        clipboardHelper.selectAll()
        clipboardHelper.copy()
    }

    TextEdit {
        id: clipboardHelper
        visible: false
    }

    Loader {
        id: saveDialogLoader
        active: false
        sourceComponent: Dialogs.FileDialog {
            fileMode: Dialogs.FileDialog.SaveFile
            selectedFile: root.fileName
            onAccepted: root.account.transfers.save(root.mediaMxc, root.mediaEncrypted, selectedFile)
        }
    }
    function openSaveDialog() {
        saveDialogLoader.active = true
        saveDialogLoader.item.open()
    }

    /** The download under way to open the file, if any. */
    property string openTransferId: ""

    Connections {
        target: root.account.transfers
        function onFinished(transferId, error) {
            if (transferId === root.openTransferId) {
                root.openTransferId = ""
                if (error.length > 0) {
                    applicationWindow().showPassiveNotification(i18nc("@info", "Could not open %1: %2", root.fileName, error))
                }
            }
        }
    }

    // A message from someone else arriving while the room is open fades in, rising a little;
    // the first time its row is made only (scrolling back to it doesn't play it again).
    function playArrival() {
        arrival.complete()
        if (root.timeline && root.timeline.takeFresh(root.index)) {
            arrival.restart()
        }
    }
    Component.onCompleted: playArrival()
    ListView.onReused: playArrival()
    transform: Translate {
        id: arrivalShift
    }
    ParallelAnimation {
        id: arrival
        NumberAnimation {
            target: root
            property: "opacity"
            from: 0
            to: 1
            duration: Kirigami.Units.longDuration
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            target: arrivalShift
            property: "y"
            from: Kirigami.Units.gridUnit
            to: 0
            duration: Kirigami.Units.longDuration
            easing.type: Easing.OutCubic
        }
    }

    /** Kept free right of every message for who has read up to it: nothing reflows as they read. */
    readonly property real receiptsWidth: Kirigami.Units.iconSizes.small * 3 + Kirigami.Units.gridUnit
    // In bridged rooms, how far the user's own message got: one tick when the network has it, two
    // when it reached someone. Left of who has read it; given up when there are too many of them to
    // fit (they say as much). A failure is spelled out under the message.
    Row {
        id: deliveryTicks
        readonly property bool delivered: root.bridgeDelivery === "delivered"
        x: (readByRow.visible ? readByRow.x - Kirigami.Units.smallSpacing : root.width - root.rightPadding) - width
        y: root.contentItem.y + messageRow.y + messageRow.height - height
        visible: (delivered || root.bridgeDelivery === "sent") && messageRow.visible && root.readBy.length <= 3
        // The two ticks overlap into the usual double one.
        spacing: -Math.round(tickSize * 0.65)
        opacity: 0.7
        readonly property int tickSize: Math.round(Kirigami.Units.iconSizes.small * 0.75)
        Repeater {
            model: deliveryTicks.delivered ? 2 : 1
            delegate: Kirigami.Icon {
                width: deliveryTicks.tickSize
                height: width
                source: "checkmark"
                color: Kirigami.Theme.textColor
                isMask: true
            }
        }
        HoverHandler {
            id: ticksHover
        }
        readonly property string description: delivered ? i18nc("@info:tooltip a message in a bridged room", "Delivered")
                                                        : i18nc("@info:tooltip a message in a bridged room", "Sent to the network")
        QQC2.ToolTip.visible: ticksHover.hovered
        QQC2.ToolTip.text: description
        Accessible.role: Accessible.StaticText
        Accessible.name: description
    }

    // Who has read up to here: at the right, level with the message's last line.
    Row {
        id: readByRow
        readonly property Item line: root.isState ? stateLine : messageRow
        x: root.width - root.rightPadding - width
        y: root.contentItem.y + line.y + line.height - height
        visible: root.readBy.length > 0 && line.visible
        spacing: -Kirigami.Units.smallSpacing
        Repeater {
            model: root.readBy.slice(0, 3)
            delegate: RoundAvatar {
                required property var modelData
                width: Kirigami.Units.iconSizes.small
                height: width
                name: modelData.name
                source: modelData.avatar
            }
        }
        QQC2.Label {
            visible: root.readBy.length > 3
            leftPadding: Kirigami.Units.smallSpacing
            anchors.verticalCenter: parent.verticalCenter
            text: "+" + (root.readBy.length - 3)
            font: Style.smallFont
            opacity: 0.7
        }
        HoverHandler {
            id: readByHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            onTapped: readersPopup.open()
        }
        QQC2.ToolTip.visible: readByHover.hovered && !readersPopup.opened
        QQC2.ToolTip.text: i18nc("@info:tooltip", "Read by %1", root.readBy.map(user => user.name).join(", "))
        Accessible.role: Accessible.Button
        Accessible.name: i18nc("@action:button", "Read by %1", root.readBy.map(user => user.name).join(", "))
        Accessible.onPressAction: readersPopup.open()
    }

    /** "21:05" today, else the date too. */
    function readTime(ms) {
        if (!ms) {
            return ""
        }
        const when = new Date(ms)
        const today = new Date()
        const sameDay = when.toDateString() === today.toDateString()
        return sameDay ? Qt.formatTime(when, Qt.locale().timeFormat(Locale.ShortFormat))
                       : Qt.formatDateTime(when, Qt.locale().dateTimeFormat(Locale.ShortFormat))
    }

    // Who has read up to here, and when: opened from the read avatars.
    QQC2.Popup {
        id: readersPopup
        parent: readByRow
        x: readByRow.width - width
        y: readByRow.height + Kirigami.Units.smallSpacing
        margins: Kirigami.Units.smallSpacing
        padding: Kirigami.Units.smallSpacing
        width: Kirigami.Units.gridUnit * 16
        height: Math.min(readersList.contentHeight + topPadding + bottomPadding, Kirigami.Units.gridUnit * 18)
        contentItem: ListView {
            id: readersList
            clip: true
            interactive: contentHeight > height
            model: readersPopup.opened ? root.readBy.slice().sort((a, b) => (b.timestamp || 0) - (a.timestamp || 0)) : []
            header: Kirigami.Heading {
                width: ListView.view.width
                level: 5
                padding: Kirigami.Units.smallSpacing
                text: i18ncp("@title", "Read by %1 person", "Read by %1 people", root.readBy.length)
            }
            delegate: QQC2.ItemDelegate {
                id: reader
                required property var modelData
                width: ListView.view.width
                text: modelData.name
                Accessible.name: modelData.name + " " + root.readTime(modelData.timestamp)
                onClicked: {
                    readersPopup.close()
                    root.userRequested(modelData.userId, modelData.name, modelData.avatar)
                }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    RoundAvatar {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                        name: reader.modelData.name
                        source: reader.modelData.avatar
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: reader.modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: reader.modelData.userId
                            textFormat: Text.PlainText
                            font: Style.smallFont
                            opacity: 0.7
                            elide: Text.ElideRight
                        }
                    }
                    QQC2.Label {
                        text: root.readTime(reader.modelData.timestamp)
                        font: Style.smallFont
                        opacity: 0.7
                    }
                }
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        // Day separator, between this message and the older one above it.
        QQC2.Label {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.smallSpacing
            visible: root.dayLabel.length > 0
            text: root.dayLabel
            font: Style.smallFont
            color: Style.mix(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.75)
            leftPadding: Kirigami.Units.largeSpacing
            rightPadding: Kirigami.Units.largeSpacing
            topPadding: 2
            bottomPadding: 2
            background: Rectangle {
                radius: height / 2
                color: Qt.alpha(Kirigami.Theme.textColor, 0.07)
            }
        }

        // State changes: one centred line.
        QQC2.Label {
            id: stateLine
            Layout.fillWidth: true
            Layout.leftMargin: root.avatarSize + Kirigami.Units.largeSpacing
            Layout.rightMargin: root.receiptsWidth
            visible: root.isState
            text: root.plainText
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font: root.kind === "hidden" ? root.hiddenFont : Style.smallFont
            opacity: root.kind === "hidden" ? 0.5 : 0.7
        }

        RowLayout {
            id: messageRow
            Layout.fillWidth: true
            Layout.rightMargin: root.receiptsWidth
            visible: !root.isState
            spacing: 0

            // Pushes the user's own bubbles to the right.
            Item {
                visible: root.ownSide
                Layout.fillWidth: true
            }
            Item {
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: root.ownSide ? 0 : root.avatarSize
                Layout.preferredHeight: root.showHeader && !root.ownSide ? root.avatarSize : 1
                Layout.rightMargin: Kirigami.Units.largeSpacing

                RoundAvatar {
                    anchors.fill: parent
                    visible: root.showHeader && !root.ownSide
                    name: root.senderName
                    source: root.senderAvatar
                    TapHandler {
                        onTapped: root.userRequested(root.sender, root.accountName, root.viaSender.length > 0 ? "" : root.senderAvatar)
                    }
                    HoverHandler {
                        cursorShape: Qt.PointingHandCursor
                    }
                }
                // A message under the same header: its time, in the avatar's column while
                // hovered (outside the layout, so nothing moves); beside the user's own bubbles.
                QQC2.Label {
                    id: hoverTime
                    anchors.right: parent.right
                    // On the first line's baseline (the top, beside media).
                    y: root.bubblePadding + (root.isMedia ? 0 : Math.round(body.topPadding + bodyMetrics.ascent - hoverTime.baselineOffset))
                    visible: !root.showHeader && root.hovered
                    text: root.timeText
                    font: Style.smallFont
                    opacity: 0.6
                }
            }

            ColumnLayout {
                id: contentColumn
                Layout.fillWidth: !root.bubbles
                // A bubble is as wide as what is in it.
                Layout.preferredWidth: root.bubbles ? Math.min(Math.ceil(implicitWidth), root.contentMaxWidth) : -1
                Layout.margins: root.bubblePadding
                spacing: Kirigami.Units.smallSpacing

                // Sender and time. Not a layout: the name takes its full width, up to what the time
                // leaves (a RowLayout kept cutting it short).
                Row {
                    id: header
                    Layout.fillWidth: true
                    // Said outright: the name's width depends on the row's.
                    Layout.preferredWidth: Math.ceil((senderLabel.visible ? senderLabel.implicitWidth + spacing : 0)
                                                     + (viaLabel.visible ? viaLabel.implicitWidth + spacing : 0) + timeLabel.implicitWidth)
                    visible: root.showHeader
                    spacing: Kirigami.Units.smallSpacing
                    QQC2.Label {
                        id: senderLabel
                        visible: !root.ownSide || root.viaSender.length > 0
                        anchors.baseline: timeLabel.baseline
                        width: Math.min(implicitWidth, Math.max(0, header.width - timeLabel.implicitWidth - viaLabel.width - header.spacing * 2))
                        text: root.senderName
                        textFormat: Text.PlainText
                        font.bold: true
                        color: Style.senderColors[root.senderColor]
                        elide: Text.ElideRight
                        TapHandler {
                            // Another profile's name isn't an account to mention: the one after it is.
                            enabled: root.viaSender.length === 0
                            onTapped: root.mentionRequested(root.sender, root.senderName)
                        }
                        QQC2.ToolTip.text: root.viaSender.length > 0
                            ? i18nc("@info:tooltip", "Name and picture chosen by %1, who sent this message", root.viaSender)
                            : i18nc("@info:tooltip", "Mention %1", root.senderName)
                        QQC2.ToolTip.visible: senderHover.hovered
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                        HoverHandler {
                            id: senderHover
                            cursorShape: root.viaSender.length > 0 ? Qt.ArrowCursor : Qt.PointingHandCursor
                        }
                    }
                    // MSC4144: sent as another profile by this account. Its ID, as plain to read as the
                    // name: anyone can send under any name.
                    QQC2.Label {
                        id: viaLabel
                        visible: root.viaSender.length > 0
                        // Half the row, or more where the name leaves it.
                        width: visible ? Math.min(implicitWidth, Math.max(header.width / 2, header.width - timeLabel.implicitWidth
                                                                                              - senderLabel.implicitWidth - header.spacing * 2)) : 0
                        anchors.baseline: timeLabel.baseline
                        text: i18nc("@info a message sent on someone's behalf", "via %1", root.viaSender)
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: Style.senderColors[root.accountColor]
                        TapHandler {
                            onTapped: root.mentionRequested(root.sender, root.accountName)
                        }
                        QQC2.ToolTip.text: i18nc("@info:tooltip", "Sent by %1 (%2). Click to mention.", root.accountName, root.viaSender)
                        QQC2.ToolTip.visible: viaHover.hovered
                        QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                        HoverHandler {
                            id: viaHover
                            cursorShape: Qt.PointingHandCursor
                        }
                    }
                    QQC2.Label {
                        id: timeLabel
                        text: root.timeText
                        font: Style.smallFont
                        opacity: 0.6
                    }
                }

                // Deleted: by whom and why, and a way to see (or hide again) what it said.
                RowLayout {
                    Layout.fillWidth: true
                    visible: root.redacted
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: "edit-delete"
                        color: root.viewingRedacted ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                        isMask: true
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: root.redactionInfo.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
                            + " · <a href=\"kmuks:redacted\">" + (root.viewingRedacted ? i18nc("@action:button", "Hide content") : i18nc("@action:button", "View content")) + "</a>"
                        textFormat: Text.StyledText
                        wrapMode: Text.Wrap
                        font: Style.smallFont
                        color: root.viewingRedacted ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.disabledTextColor
                        linkColor: Kirigami.Theme.linkColor
                        onLinkActivated: root.timeline.viewRedacted(root.eventId, !root.viewingRedacted)
                        HoverHandler {
                            cursorShape: parent.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
                        }
                    }
                }

                // A message in a thread, in the main timeline: which thread (like gomuks' small threads).
                QQC2.AbstractButton {
                    id: threadLine
                    Layout.fillWidth: true
                    visible: root.threadRoot.length > 0
                    hoverEnabled: true
                    Accessible.name: i18nc("@action:button", "Open thread: %1", root.threadRootText)
                    onClicked: root.threadRequested(root.threadRoot)
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        Kirigami.Icon {
                            Layout.preferredWidth: Kirigami.Units.iconSizes.small
                            Layout.preferredHeight: Kirigami.Units.iconSizes.small
                            source: "dialog-messages"
                            opacity: 0.7
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: i18nc("@info in a thread started by a message", "Thread: %1", root.threadRootText)
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            maximumLineCount: 1
                            font: Style.smallFont
                            color: threadLine.hovered ? Kirigami.Theme.linkColor : Kirigami.Theme.disabledTextColor
                        }
                    }
                }

                // Quoted message this one replies to.
                QQC2.AbstractButton {
                    id: quote
                    Layout.fillWidth: true
                    Layout.maximumWidth: Math.ceil(implicitWidth)
                    visible: root.replyToEventId.length > 0
                    hoverEnabled: true
                    leftPadding: Kirigami.Units.smallSpacing
                    rightPadding: Kirigami.Units.largeSpacing
                    topPadding: Kirigami.Units.smallSpacing
                    bottomPadding: Kirigami.Units.smallSpacing
                    background: Rectangle {
                        radius: Style.rowRadius
                        color: Qt.alpha(Kirigami.Theme.textColor, quote.hovered ? 0.1 : 0.05)
                    }
                    onClicked: root.ListView.view.jumpToEvent(root.replyToEventId)
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.largeSpacing
                        Rectangle {
                            Layout.fillHeight: true
                            Layout.preferredWidth: 3
                            radius: 1.5
                            color: Kirigami.Theme.highlightColor
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: root.replySenderName
                                textFormat: Text.PlainText
                                font.bold: true
                                elide: Text.ElideRight
                            }
                            QQC2.Label {
                                Layout.fillWidth: true
                                text: root.replyText
                                textFormat: Text.PlainText
                                font: Style.smallFont
                                elide: Text.ElideRight
                                maximumLineCount: 2
                                wrapMode: Text.Wrap
                                opacity: 0.8
                            }
                        }
                    }
                }


                // A gallery: its pictures and videos as tiles.
                Loader {
                    active: root.kind === "gallery"
                    visible: active
                    sourceComponent: Component {
                        GridLayout {
                            id: galleryGrid
                            // Round corners around the whole, as for a single picture.
                            layer.enabled: galleryGrid.visible && GraphicsInfo.api !== GraphicsInfo.Software
                            layer.textureSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
                            layer.effect: Kirigami.ShadowedTexture {
                                radius: Style.rowRadius
                                color: "transparent"
                            }
                            readonly property real maxWidth: Math.min((root.timeline.prefs.max_image_width || 320) * 1.5,
                                                                      root.contentMaxWidth)
                            readonly property int count: visible ? root.gallery.length : 0
                            columns: count <= 1 ? 1 : (count === 2 || count === 4 ? 2 : 3)
                            columnSpacing: 2
                            rowSpacing: 2
                            readonly property real tile: (maxWidth - (columns - 1) * columnSpacing) / columns
                            // One spoiler hides them all: a click shows them all, too.
                            readonly property var warned: root.gallery.find(item => item.warning.length > 0)
                            readonly property bool revealed: root.mediaShown || (root.showsPreviews && !warned)

                            Repeater {
                                model: galleryGrid.visible ? root.gallery : []
                                delegate: Item {
                                    id: tile
                                    required property var modelData
                                    required property int index
                                    readonly property bool isVideo: modelData.kind === "video"
                                    readonly property url preview: modelData.thumbnailUrl.toString().length > 0 ? modelData.thumbnailUrl
                                                                 : (isVideo ? "" : modelData.url)
                                    Layout.preferredWidth: galleryGrid.tile
                                    Layout.preferredHeight: galleryGrid.tile
                                    clip: true

                                    Image {
                                        anchors.fill: parent
                                        source: tile.modelData.blurhashUrl
                                        fillMode: Image.PreserveAspectCrop
                                        visible: tileImage.status !== Image.Ready
                                    }
                                    Rectangle {
                                        anchors.fill: parent
                                        visible: tile.modelData.blurhashUrl.toString().length === 0 && tileImage.status !== Image.Ready
                                        color: Kirigami.Theme.alternateBackgroundColor
                                    }
                                    Image {
                                        id: tileImage
                                        anchors.fill: parent
                                        source: galleryGrid.revealed ? tile.preview : ""
                                        sourceSize.width: galleryGrid.tile * Screen.devicePixelRatio * 1.5
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        autoTransform: true
                                    }
                                    Kirigami.Icon {
                                        anchors.centerIn: parent
                                        width: Kirigami.Units.iconSizes.large
                                        height: width
                                        visible: tile.isVideo && galleryGrid.revealed
                                        source: "media-playback-start"
                                        color: "white"
                                    }
                                    QQC2.Button {
                                        anchors.centerIn: parent
                                        visible: !galleryGrid.revealed
                                        icon.name: "view-visible"
                                        text: galleryGrid.warned ? root.warningLabel(galleryGrid.warned.warning, galleryGrid.warned.warningText).replace(/&/g, "&&")
                                                                 : i18nc("@action:button show pictures", "Show")
                                        width: Math.min(implicitWidth, parent.width - Kirigami.Units.smallSpacing * 2)
                                        display: galleryGrid.tile > Kirigami.Units.gridUnit * 6 ? QQC2.AbstractButton.TextBesideIcon : QQC2.AbstractButton.IconOnly
                                        onClicked: root.mediaShown = true
                                    }
                                    QQC2.Label {
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        anchors.margins: Kirigami.Units.smallSpacing
                                        visible: tile.isVideo && text.length > 0
                                        text: tile.modelData.duration
                                        color: "white"
                                        font: Style.smallFont
                                        style: Text.Outline
                                        styleColor: "black"
                                    }
                                    TapHandler {
                                        onTapped: {
                                            if (!galleryGrid.revealed) {
                                                root.mediaShown = true
                                            } else if (tile.isVideo) {
                                                root.account.transfers.open(tile.modelData.mxc, tile.modelData.encrypted, tile.modelData.fileName)
                                            } else {
                                                applicationWindow().openImage({
                                                    account: root.account,
                                                    source: tile.modelData.url,
                                                    mxc: tile.modelData.mxc,
                                                    encrypted: tile.modelData.encrypted,
                                                    fileName: tile.modelData.fileName,
                                                    previewSource: tileImage.status === Image.Ready ? tile.preview : tile.modelData.blurhashUrl,
                                                    mediaWidth: tile.modelData.width,
                                                    mediaHeight: tile.modelData.height
                                                })
                                            }
                                        }
                                    }
                                    HoverHandler {
                                        cursorShape: Qt.PointingHandCursor
                                    }
                                    Accessible.role: Accessible.Graphic
                                    Accessible.name: tile.modelData.fileName
                                }
                            }
                        }
                    }
                }

                // Pictures and stickers.
                Loader {
                    active: root.isMedia
                    visible: active
                    Layout.preferredWidth: item ? item.wantedWidth : 0
                    Layout.preferredHeight: item ? item.wantedHeight : 0
                    sourceComponent: Component {
                        Image {
                            id: picture
                            // gomuks' max_image_width (320 by default), in logical pixels.
                            readonly property real maxWidth: Math.min(root.kind === "sticker" ? Kirigami.Units.gridUnit * 10 : (root.timeline.prefs.max_image_width || 320),
                                                                      root.contentMaxWidth)
                            // gomuks' show_media_previews: if off, nothing loads until asked (stickers aside).
                            // Spoilers and other warnings wait for a click whatever the preference.
                            readonly property bool revealed: root.mediaShown || (root.mediaWarning.length === 0 && (root.kind === "sticker" || root.showsPreviews))
                            readonly property real aspect: root.mediaWidth > 0 && root.mediaHeight > 0 ? root.mediaHeight / root.mediaWidth : 0.75
                            readonly property real wantedWidth: root.mediaWidth > 0 ? Math.min(root.mediaWidth, maxWidth) : maxWidth
                            readonly property real wantedHeight: Math.min(wantedWidth * aspect, maxWidth * 1.25)
                            // The sender's thumbnail, like xmuks: the full picture only opens in the viewer.
                            // Stickers are small anyway, and a thumbnail that fails falls back to the full one.
                            property bool thumbnailFailed: false
                            readonly property bool useThumbnail: root.kind === "image" && root.thumbnailUrl.toString().length > 0 && !thumbnailFailed
                            // A moving sticker takes its place: the still one would show through where it's transparent.
                            readonly property bool replaced: root.kind === "sticker" && gif.status === AnimatedImage.Ready
                            source: !root.isMedia || !revealed || replaced ? "" : (useThumbnail ? root.thumbnailUrl : root.mediaUrl)
                            onStatusChanged: if (status === Image.Error && useThumbnail) thumbnailFailed = true
                            sourceSize.width: wantedWidth * Screen.devicePixelRatio
                            fillMode: Image.PreserveAspectFit
                            horizontalAlignment: Image.AlignLeft
                            asynchronous: true
                            Accessible.role: Accessible.Graphic
                            Accessible.name: picture.revealed ? root.fileName : root.warningLabel(root.mediaWarning, root.mediaWarningText)
                            Accessible.onPressAction: {
                                if (!picture.revealed) {
                                    root.mediaShown = true
                                } else if (root.kind === "sticker" && root.isGif) {
                                    gif.start()
                                } else {
                                    openViewer()
                                }
                            }
                            // Round corners, as RoundAvatar does it.
                            layer.enabled: root.kind === "image" && status === Image.Ready && GraphicsInfo.api !== GraphicsInfo.Software
                            layer.textureSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
                            layer.effect: Kirigami.ShadowedTexture {
                                radius: Style.rowRadius
                                color: "transparent"
                            }

                            function openViewer() {
                                if (root.kind !== "image") {
                                    return
                                }
                                applicationWindow().openImage({
                                    account: root.account,
                                    source: root.mediaUrl,
                                    mxc: root.mediaMxc,
                                    encrypted: root.mediaEncrypted,
                                    fileName: root.fileName,
                                    previewSource: picture.useThumbnail ? root.thumbnailUrl : root.blurhashUrl,
                                    mediaWidth: root.mediaWidth,
                                    mediaHeight: root.mediaHeight
                                })
                            }

                            TapHandler {
                                enabled: root.kind === "image" || root.isGif || !picture.revealed
                                onTapped: {
                                    if (!picture.revealed) {
                                        root.mediaShown = true
                                    } else if (root.isGif && !gif.playing) {
                                        gif.start()
                                    } else {
                                        picture.openViewer()
                                    }
                                }
                            }

                            // A GIF (sticker or picture) moves: by itself (gomuks' autoplay_gifs), or once clicked.
                            AnimatedImage {
                                id: gif
                                property string fetchId: ""
                                readonly property bool wanted: root.isGif && picture.revealed
                                                               && root.timeline.prefs.autoplay_gifs === true
                                function start() {
                                    if (gif.fetchId.length === 0) {
                                        gif.fetchId = root.account.transfers.fetch(root.mediaMxc, root.mediaEncrypted, root.fileName)
                                    }
                                }
                                onWantedChanged: if (wanted) start()
                                // The list reuses its messages for others: not with this one's GIF.
                                readonly property string mxc: root.mediaMxc
                                onMxcChanged: {
                                    gif.source = ""
                                    gif.fetchId = ""
                                    Qt.callLater(() => { if (gif.wanted) gif.start() })
                                }
                                Component.onCompleted: if (wanted) start()
                                anchors.fill: parent
                                fillMode: Image.PreserveAspectFit
                                horizontalAlignment: Image.AlignLeft
                                visible: status === AnimatedImage.Ready && picture.revealed
                                playing: status === AnimatedImage.Ready
                                Connections {
                                    target: gif.fetchId.length > 0 ? root.account.transfers : null
                                    function onFetched(transferId, file, error) {
                                        if (transferId === gif.fetchId && file.toString().length > 0) {
                                            gif.source = file
                                        }
                                    }
                                }
                            }
                            QQC2.Label {
                                anchors.left: parent.left
                                anchors.bottom: parent.bottom
                                anchors.margins: Kirigami.Units.smallSpacing
                                visible: root.isGif && picture.revealed && gif.status !== AnimatedImage.Ready
                                text: "GIF"
                                color: "white"
                                font.bold: true
                                padding: 2
                                background: Rectangle {
                                    color: Qt.rgba(0, 0, 0, 0.6)
                                    radius: 2
                                }
                            }
                            HoverHandler {
                                cursorShape: root.kind === "image" || (root.isGif && !gif.playing) ? Qt.PointingHandCursor : Qt.ArrowCursor
                            }

                            Rectangle {
                                anchors.fill: parent
                                visible: picture.status !== Image.Ready && !picture.replaced
                                color: Kirigami.Theme.alternateBackgroundColor
                                radius: Style.rowRadius
                                // The sender's blurhash, at the picture's size, until the picture is in.
                                Image {
                                    anchors.fill: parent
                                    visible: root.blurhashUrl.toString().length > 0 && picture.status !== Image.Error
                                    source: visible ? root.blurhashUrl : ""
                                    sourceSize.width: 32
                                    sourceSize.height: Math.max(1, Math.round(32 * picture.aspect))
                                    fillMode: Image.Stretch
                                    smooth: true
                                }
                                QQC2.BusyIndicator {
                                    anchors.centerIn: parent
                                    running: picture.status === Image.Loading
                                    visible: running
                                }
                                QQC2.Button {
                                    anchors.centerIn: parent
                                    visible: !picture.revealed
                                    icon.name: "view-visible"
                                    text: root.mediaWarning.length > 0 ? root.warningLabel(root.mediaWarning, root.mediaWarningText).replace(/&/g, "&&")
                                                                       : i18nc("@action:button show a picture", "Show")
                                    width: Math.min(implicitWidth, parent.width - Kirigami.Units.smallSpacing * 2)
                                    onClicked: root.mediaShown = true
                                }
                                Kirigami.Icon {
                                    anchors.centerIn: parent
                                    visible: picture.status === Image.Error
                                    source: "image-missing"
                                }
                            }
                        }
                    }
                }

                // A shared location: where it is, and a way to see it on a map.
                Loader {
                    active: root.kind === "location" && !!root.location
                    visible: active
                    Layout.fillWidth: true
                    Layout.preferredWidth: root.cardWidth(Kirigami.Units.gridUnit * 24)
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 24
                    sourceComponent: Component {
                        QQC2.Control {
                            padding: Kirigami.Units.largeSpacing
                            background: Rectangle {
                                color: Kirigami.Theme.alternateBackgroundColor
                                radius: Style.rowRadius
                            }
                            contentItem: ColumnLayout {
                                spacing: Kirigami.Units.largeSpacing
                                // gomuks' map_provider: leaflet draws the map (its tiles from leaflet_tile_template).
                                MapPreview {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Kirigami.Units.gridUnit * 9
                                    visible: (root.timeline.prefs.map_provider || "leaflet") === "leaflet"
                                    latitude: root.location.latitude
                                    longitude: root.location.longitude
                                    tileTemplate: root.timeline.prefs.leaflet_tile_template || "https://tile.openstreetmap.org/{z}/{x}/{y}.png"
                                    TapHandler {
                                        onTapped: Qt.openUrlExternally("https://www.openstreetmap.org/?mlat=%1&mlon=%2#map=16/%1/%2"
                                                                       .arg(root.location.latitude).arg(root.location.longitude))
                                    }
                                    HoverHandler {
                                        cursorShape: Qt.PointingHandCursor
                                    }
                                }
                                RowLayout {
                                    spacing: Kirigami.Units.largeSpacing
                                    Kirigami.Icon {
                                        source: "mark-location"
                                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                                        Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        QQC2.Label {
                                            Layout.fillWidth: true
                                            text: root.location && root.location.description ? root.location.description : i18nc("@info", "Location")
                                            textFormat: Text.PlainText
                                            wrapMode: Text.Wrap
                                            font.bold: true
                                        }
                                        QQC2.Label {
                                            text: root.location ? "%1, %2".arg(root.location.latitude.toFixed(5)).arg(root.location.longitude.toFixed(5)) : ""
                                            font: Style.smallFont
                                            opacity: 0.7
                                        }
                                    }
                                    QQC2.Button {
                                        text: i18nc("@action:button", "Open Map")
                                        display: parent.width < Kirigami.Units.gridUnit * 16 ? QQC2.AbstractButton.IconOnly : QQC2.AbstractButton.TextBesideIcon
                                        QQC2.ToolTip.text: text
                                        QQC2.ToolTip.visible: hovered && display === QQC2.AbstractButton.IconOnly
                                        icon.name: "map-flat"
                                        onClicked: Qt.openUrlExternally("https://www.openstreetmap.org/?mlat=%1&mlon=%2#map=16/%1/%2"
                                                                        .arg(root.location.latitude).arg(root.location.longitude))
                                    }
                                }
                            }
                        }
                    }
                }

                Loader {
                    active: root.kind === "poll"
                    visible: active
                    Layout.fillWidth: true
                    Layout.preferredWidth: root.cardWidth(Kirigami.Units.gridUnit * 24)
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 24
                    sourceComponent: Component {
                        PollView {
                            account: root.account
                            timeline: root.timeline
                            roomId: root.timeline.roomId
                            eventId: root.eventId
                            sender: root.sender
                            poll: root.poll
                        }
                    }
                }

                Loader {
                    active: root.kind === "video"
                    visible: active
                    sourceComponent: Component {
                        VideoPlayer {
                            account: root.account
                            mxc: root.mediaMxc
                            encrypted: root.mediaEncrypted
                            fileName: root.fileName
                            thumbnailUrl: root.thumbnailUrl
                            blurhashUrl: root.blurhashUrl
                            mediaWidth: root.mediaWidth
                            mediaHeight: root.mediaHeight
                            durationText: root.duration
                            gifLike: root.isGif
                            autoplay: root.timeline.prefs.autoplay_gifs === true
                            revealed: root.mediaShown || (root.showsPreviews && root.mediaWarning.length === 0)
                            warning: root.warningLabel(root.mediaWarning, root.mediaWarningText)
                            onRevealRequested: root.mediaShown = true
                            maxWidth: Math.min(root.timeline.prefs.max_image_width || 320,
                                               root.contentMaxWidth)
                        }
                    }
                }

                Loader {
                    active: root.kind === "audio"
                    visible: active
                    Layout.fillWidth: true
                    Layout.preferredWidth: root.cardWidth(Kirigami.Units.gridUnit * (root.isVoice ? 18 : 24))
                    Layout.maximumWidth: Kirigami.Units.gridUnit * (root.isVoice ? 18 : 24)
                    sourceComponent: Component {
                        AudioPlayer {
                            account: root.account
                            mxc: root.mediaMxc
                            encrypted: root.mediaEncrypted
                            fileName: root.fileName
                            voice: root.isVoice
                            waveform: root.waveform
                            durationText: root.duration
                            fileSize: root.fileSize
                        }
                    }
                }

                // Files: what it is, and ways to get at it.
                Loader {
                    active: root.isAttachment
                    visible: active
                    Layout.fillWidth: true
                    Layout.preferredWidth: root.cardWidth(Kirigami.Units.gridUnit * 24)
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 24
                    sourceComponent: Component {
                        QQC2.Control {
                            padding: Kirigami.Units.smallSpacing
                            background: Rectangle {
                                color: Kirigami.Theme.alternateBackgroundColor
                                radius: Style.rowRadius
                            }
                            contentItem: RowLayout {
                                spacing: Kirigami.Units.smallSpacing

                                Item {
                                    Layout.preferredWidth: root.kind === "video" && root.thumbnailUrl.toString().length > 0 ? Kirigami.Units.gridUnit * 6 : Kirigami.Units.iconSizes.medium
                                    Layout.preferredHeight: root.kind === "video" && root.thumbnailUrl.toString().length > 0 ? Kirigami.Units.gridUnit * 4 : Kirigami.Units.iconSizes.medium
                                    Image {
                                        anchors.fill: parent
                                        visible: thumbnail.visible && thumbnail.status !== Image.Ready && root.blurhashUrl.toString().length > 0
                                        source: visible ? root.blurhashUrl : ""
                                        sourceSize.width: 32
                                        sourceSize.height: 24
                                        fillMode: Image.Stretch
                                        smooth: true
                                    }
                                    Image {
                                        id: thumbnail
                                        anchors.fill: parent
                                        visible: root.kind === "video" && root.thumbnailUrl.toString().length > 0
                                        source: visible ? root.thumbnailUrl : ""
                                        sourceSize.width: width * Screen.devicePixelRatio
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                    }
                                    Kirigami.Icon {
                                        anchors.centerIn: parent
                                        width: Kirigami.Units.iconSizes.medium
                                        height: width
                                        source: root.kind === "video" ? "media-playback-start"
                                              : root.kind === "audio" ? "audio-x-generic"
                                              : "text-x-generic"
                                    }
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0
                                    QQC2.Label {
                                        Layout.fillWidth: true
                                        text: root.fileName
                                        textFormat: Text.PlainText
                                        elide: Text.ElideMiddle
                                    }
                                    QQC2.Label {
                                        Layout.fillWidth: true
                                        text: [root.duration, root.fileSize].filter(s => s.length > 0).join(" · ")
                                        visible: text.length > 0
                                        font: Style.smallFont
                                        opacity: 0.7
                                    }
                                }
                                QQC2.ToolButton {
                                    visible: root.mediaMxc.length > 0
                                    icon.name: "document-open"
                                    text: i18nc("@action:button", "Open")
                                    display: QQC2.AbstractButton.IconOnly
                                    enabled: !openBusy.running
                                    onClicked: {
                                        root.openTransferId = root.account.transfers.open(root.mediaMxc, root.mediaEncrypted, root.fileName)
                                    }
                                    QQC2.ToolTip.text: text
                                    QQC2.ToolTip.visible: hovered
                                    QQC2.BusyIndicator {
                                        id: openBusy
                                        anchors.fill: parent
                                        running: root.openTransferId.length > 0
                                        visible: running
                                    }
                                }
                                QQC2.ToolButton {
                                    visible: root.mediaMxc.length > 0
                                    icon.name: "document-save-as"
                                    text: i18nc("@action:button", "Save As…")
                                    display: QQC2.AbstractButton.IconOnly
                                    onClicked: root.openSaveDialog()
                                    QQC2.ToolTip.text: text
                                    QQC2.ToolTip.visible: hovered
                                }
                            }
                        }
                    }
                }

                // Text body (for media, the caption, under it).
                RowLayout {
                    Layout.fillWidth: true
                    visible: root.text.length > 0
                    spacing: Kirigami.Units.smallSpacing

                    FontMetrics {
                        id: bodyMetrics
                        font: body.font
                    }
                    TextEdit {
                        id: body
                        Layout.fillWidth: true
                        readonly property bool hasSpoilers: root.text.includes("class=\"hicli-spoiler\"")
                        readonly property string pilledText: root.hasPills ? Style.markPills(root.account, root.text) : root.text
                        readonly property string quotedText: root.text.includes("<blockquote") ? root.markQuotes(pilledText) : pilledText
                        // Spoilers: the text in the colour of its background until clicked.
                        readonly property string shownText: hasSpoilers ? root.markSpoilers(quotedText, root.spoilersShown) : quotedText
                        text: (root.kind === "emote" ? "* " + root.senderName.replace(/&/g, "&amp;").replace(/</g, "&lt;") + " " + shownText
                                                     : shownText)
                              + (root.edited ? " <a href=\"kmuks:edits\" style=\"color: " + Kirigami.Theme.disabledTextColor
                                               + "; font-size: small; text-decoration: none\">"
                                               + i18nc("@info a message was edited", "(edited)") + "</a>" : "")
                        textFormat: TextEdit.RichText
                        readOnly: true
                        selectByMouse: true
                        wrapMode: Text.Wrap
                        color: Kirigami.Theme.textColor
                        selectedTextColor: Kirigami.Theme.highlightedTextColor
                        selectionColor: Kirigami.Theme.highlightColor
                        font.pointSize: root.bigEmoji ? Kirigami.Theme.defaultFont.pointSize * 3 : Kirigami.Theme.defaultFont.pointSize
                        font.italic: root.kind === "redacted" || root.kind === "encrypted"
                        opacity: root.kind === "notice" || root.kind === "redacted" || root.kind === "encrypted" || root.sendState === "sending" ? 0.7 : 1
                        onLinkActivated: link => {
                            if (link === "kmuks:spoiler") {
                                root.spoilersShown = true
                            } else if (link === "kmuks:edits") {
                                root.openEditHistory()
                            } else {
                                applicationWindow().openLink(link)
                            }
                        }
                        // Behind the text.
                        Loader {
                            z: -1
                            active: root.hasPills || root.text.includes("<blockquote")
                            sourceComponent: TextBackground {
                                edit: body
                                account: root.account
                                quoteIndent: root.quoteIndent
                            }
                        }
                        HoverHandler {
                            cursorShape: body.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.IBeamCursor
                        }
                    }
                }

                Repeater {
                    model: root.timeline.prefs.render_url_previews !== false ? root.previews : []
                    delegate: LinkPreview {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.maximumWidth: Kirigami.Units.gridUnit * 24
                        preview: modelData
                        showImage: root.timeline.prefs.show_media_previews !== false
                    }
                }

                // MSC4604 buttons: in rows when the message says so, else one wrapping row.
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.buttons.length > 0
                    spacing: Kirigami.Units.smallSpacing
                    Repeater {
                        model: {
                            const buttons = root.buttons
                            if (buttons.length === 0 || buttons.some(b => b.row === 0)) {
                                return buttons.length > 0 ? [buttons] : []
                            }
                            const rows = []
                            for (const button of buttons) {
                                if (rows.length < button.row) {
                                    rows.push([])
                                }
                                rows[rows.length - 1].push(button)
                            }
                            return rows
                        }
                        delegate: Flow {
                            id: buttonRow
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: root.rowWidth(buttonRow)
                            spacing: Kirigami.Units.smallSpacing
                            Repeater {
                                model: parent.modelData
                                delegate: QQC2.Button {
                                    id: messageButton
                                    required property var modelData
                                    readonly property var colors: ({
                                        primary: Kirigami.Theme.highlightColor,
                                        success: Kirigami.Theme.positiveTextColor,
                                        warning: Kirigami.Theme.neutralTextColor,
                                        danger: Kirigami.Theme.negativeTextColor
                                    })
                                    readonly property bool hasImage: modelData.imageUrl.toString().length > 0
                                    // The style pads around its own text, which these buttons don't use.
                                    leftPadding: Kirigami.Units.largeSpacing
                                    rightPadding: Kirigami.Units.largeSpacing
                                    topPadding: Kirigami.Units.smallSpacing
                                    bottomPadding: Kirigami.Units.smallSpacing
                                    // Not the button's text: the desktop style draws that itself, under ours.
                                    readonly property string shownText: (modelData.emoji.length > 0 && !hasImage ? modelData.emoji + (modelData.label.length > 0 ? " " : "") : "")
                                                                        + modelData.label
                                    highlighted: modelData.style === "primary"
                                    flat: modelData.style === "secondary"
                                    enabled: modelData.action !== "unsupported" && root.eventId.startsWith("$")
                                    opacity: modelData.forMe ? 1 : 0.5
                                    width: Math.min(implicitWidth, Kirigami.Units.gridUnit * 18)
                                    Accessible.name: modelData.name
                                    QQC2.ToolTip.text: modelData.action === "link" ? modelData.target
                                                     : (modelData.label.length > 30 || modelData.label.length === 0 ? modelData.name : "")
                                    QQC2.ToolTip.visible: hovered && QQC2.ToolTip.text.length > 0
                                    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
                                    contentItem: RowLayout {
                                        spacing: Kirigami.Units.smallSpacing
                                        Image {
                                            visible: messageButton.hasImage
                                            Layout.preferredHeight: Kirigami.Units.iconSizes.small
                                            Layout.preferredWidth: status === Image.Ready && implicitHeight > 0
                                                                   ? Kirigami.Units.iconSizes.small * implicitWidth / implicitHeight
                                                                   : Kirigami.Units.iconSizes.small
                                            sourceSize.height: Kirigami.Units.iconSizes.small * 2
                                            fillMode: Image.PreserveAspectFit
                                            source: messageButton.hasImage ? messageButton.modelData.imageUrl : ""
                                        }
                                        QQC2.Label {
                                            Layout.fillWidth: true
                                            visible: text.length > 0
                                            text: messageButton.shownText
                                            elide: Text.ElideRight
                                            textFormat: Text.PlainText
                                            horizontalAlignment: Text.AlignHCenter
                                            color: messageButton.colors[messageButton.modelData.style] !== undefined && !messageButton.highlighted
                                                   ? messageButton.colors[messageButton.modelData.style]
                                                   : (messageButton.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor)
                                        }
                                    }
                                    onClicked: root.pressButton(modelData)
                                }
                            }
                        }
                    }
                }

                // A thread's root: how many messages it has, and the way in.
                QQC2.Button {
                    visible: root.threadReplies > 0
                    flat: true
                    icon.name: "dialog-messages"
                    text: i18ncp("@action:button", "%1 reply in thread", "%1 replies in thread", root.threadReplies)
                    onClicked: root.threadRequested(root.eventId)
                }

                // Reactions.
                Flow {
                    id: reactionRow
                    Layout.fillWidth: true
                    Layout.preferredWidth: root.rowWidth(reactionRow)
                    visible: root.reactions.length > 0
                    spacing: Kirigami.Units.smallSpacing
                    Repeater {
                        model: root.reactions
                        // A compact pill: the emoji (or image), and the count only when it's over 1.
                        delegate: QQC2.AbstractButton {
                            id: pill
                            implicitHeight: Math.round(Kirigami.Units.gridUnit * 1.4)
                            required property var modelData
                            readonly property bool isImage: modelData.imageUrl.toString().length > 0
                            hoverEnabled: true
                            leftPadding: Kirigami.Units.smallSpacing + 2
                            rightPadding: leftPadding
                            topPadding: 2
                            bottomPadding: 2
                            text: modelData.count > 1 ? modelData.key + " " + modelData.count : modelData.key
                            Accessible.name: i18ncp("@info:tooltip", "%2: %1 reaction", "%2: %1 reactions", modelData.count, modelData.key)
                            onClicked: root.timeline.react(root.eventId, modelData.key)
                            QQC2.ToolTip.text: modelData.key
                            QQC2.ToolTip.visible: hovered && (isImage || modelData.key.length > 8)
                            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

                            background: Rectangle {
                                radius: height / 2
                                color: pill.modelData.own ? Qt.alpha(Kirigami.Theme.highlightColor, 0.3)
                                                          : (pill.hovered ? Qt.alpha(Kirigami.Theme.textColor, 0.12) : Qt.alpha(Kirigami.Theme.textColor, 0.06))
                                border.width: 1
                                border.color: pill.modelData.own ? Kirigami.Theme.highlightColor : Qt.alpha(Kirigami.Theme.textColor, 0.15)
                            }
                            contentItem: Row {
                                spacing: Kirigami.Units.smallSpacing
                                Image {
                                    visible: pill.isImage
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: visible ? Kirigami.Units.iconSizes.small : 0
                                    height: width
                                    sourceSize.height: Kirigami.Units.iconSizes.small * 2
                                    fillMode: Image.PreserveAspectFit
                                    source: pill.modelData.imageUrl
                                }
                                QQC2.Label {
                                    visible: !pill.isImage
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: pill.modelData.key
                                    textFormat: Text.PlainText
                                    elide: Text.ElideRight
                                    width: Math.min(implicitWidth, Kirigami.Units.gridUnit * 10)
                                }
                                QQC2.Label {
                                    visible: pill.modelData.count > 1
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: pill.modelData.count
                                    font: Style.smallFont
                                }
                            }
                        }
                    }
                }

                // The bridge couldn't pass it on.
                RowLayout {
                    Layout.fillWidth: true
                    visible: root.bridgeDelivery === "failed"
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: "data-warning"
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        font: Style.smallFont
                        color: Kirigami.Theme.negativeTextColor
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        text: root.bridgeError.length > 0 ? i18nc("@info", "The bridge couldn't deliver it: %1", root.bridgeError)
                                                          : i18nc("@info", "The bridge couldn't deliver it")
                    }
                }

                // Delivery state of own messages.
                RowLayout {
                    visible: root.sendState.length > 0
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        source: root.sendState === "sending" ? "content-loading-symbolic" : "data-warning"
                    }
                    QQC2.Label {
                        font: Style.smallFont
                        color: root.sendState === "sending" ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.negativeTextColor
                        text: {
                            switch (root.sendState) {
                            case "sending": return i18nc("@info", "Sending…")
                            case "unknown": return i18nc("@info", "May not have been sent")
                            default: return root.sendError.length > 0 ? i18nc("@info", "Not sent: %1", root.sendError)
                                                                      : i18nc("@info", "Not sent")
                            }
                        }
                    }
                    QQC2.Button {
                        visible: root.localId.length > 0 && root.sendState !== "sending"
                        text: i18nc("@action:button", "Retry")
                        onClicked: root.timeline.resend(root.localId)
                    }
                    QQC2.Button {
                        visible: root.localId.length > 0 && root.sendState !== "sending"
                        text: i18nc("@action:button", "Discard")
                        onClicked: root.timeline.discard(root.localId)
                    }
                }
            }
            Item {
                visible: root.bubbles && !root.ownSide
                Layout.fillWidth: true
            }
        }

        // New messages start below the last one read before the room was opened.
        RowLayout {
            Layout.fillWidth: true
            visible: root.unreadMarker
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Kirigami.Theme.negativeTextColor
            }
            QQC2.Label {
                text: i18nc("@info", "New messages")
                color: Kirigami.Theme.negativeTextColor
                font: Style.smallFont
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Kirigami.Theme.negativeTextColor
            }
        }
    }

    TapHandler {
        acceptedButtons: Qt.RightButton
        enabled: root.eventId.startsWith("$")
        onTapped: eventPoint => root.openMenu(eventPoint.position)
    }

    /** The context menu, made when wanted: most messages never need one. */
    function openMenu(at) {
        // State changes and hidden events: only what applies to them.
        const menu = (root.isState ? stateMenuComponent : menuComponent).createObject(root)
        menu.closed.connect(() => {
            // Run once the menu has given the focus back, so what it opens (the composer) keeps it.
            const after = menu.afterClose
            menu.destroy()
            if (after) {
                after()
            }
        })
        if (root.isState) {
            menu.popup()
        } else {
            // Where it was asked for (the pointer), or by the message's start.
            menu.at = at !== undefined ? at : Qt.point(Kirigami.Units.gridUnit * 3, Kirigami.Units.gridUnit)
            menu.open()
        }
    }

    Component {
        id: stateMenuComponent
        QQC2.Menu {
            QQC2.MenuItem {
                icon.name: "edit-copy"
                text: i18nc("@action:inmenu", "Copy Text")
                enabled: root.plainText.length > 0
                onTriggered: root.copyText()
            }
            QQC2.MenuItem {
                icon.name: "code-context"
                text: i18nc("@action:inmenu", "View Source")
                onTriggered: root.viewSource()
            }
        }
    }

    // A message's menu: reacting first (it's what is done most), with the whole emoji picker, and
    // the actions beside it (or under it, without the width).
    Component {
        id: menuComponent
        QQC2.Popup {
            id: menu

            /** Done after the menu has closed (see openMenu). */
            property var afterClose: null
            /** Where it was asked for, in root's coordinates. */
            property point at

            readonly property Item overlay: QQC2.Overlay.overlay
            readonly property real pickerWidth: Kirigami.Units.gridUnit * 21
            readonly property real actionsWidth: Kirigami.Units.gridUnit * 13
            readonly property bool sideBySide: overlay.width >= pickerWidth + actionsWidth + Kirigami.Units.gridUnit * 2

            function run(action) {
                menu.afterClose = action
                menu.close()
            }

            parent: overlay
            padding: Kirigami.Units.smallSpacing
            modal: false
            focus: true
            closePolicy: QQC2.Popup.CloseOnEscape | QQC2.Popup.CloseOnPressOutside
            // Next to where it was asked for, kept inside the window.
            x: {
                const p = root.mapToItem(overlay, menu.at.x, menu.at.y)
                return Math.max(0, Math.min(p.x, overlay.width - width))
            }
            y: {
                const p = root.mapToItem(overlay, menu.at.x, menu.at.y)
                return Math.max(0, Math.min(p.y, overlay.height - height))
            }
            onOpened: emojis.reset()

            contentItem: GridLayout {
                columns: menu.sideBySide ? 2 : 1
                columnSpacing: Kirigami.Units.smallSpacing
                rowSpacing: Kirigami.Units.smallSpacing

                EmojiPickerView {
                    id: emojis
                    Layout.preferredWidth: menu.pickerWidth
                    Layout.preferredHeight: menu.sideBySide ? Math.max(Kirigami.Units.gridUnit * 22, actions.implicitHeight)
                                                            : Kirigami.Units.gridUnit * 16
                    Layout.alignment: Qt.AlignTop
                    focus: true
                    account: root.account
                    roomId: root.timeline.roomId
                    roomPacks: root.timeline.prefs.show_room_emoji_packs !== false
                    allowText: true
                    onChosen: choice => {
                        if (choice.mxc !== undefined) {
                            root.timeline.react(root.eventId, choice.mxc, choice.shortcode)
                        } else {
                            root.timeline.react(root.eventId, choice.emoji)
                        }
                        menu.close()
                    }
                }

                Kirigami.Separator {
                    visible: !menu.sideBySide
                    Layout.fillWidth: true
                }

                // The actions, most used first.
                GridLayout {
                    id: actions
                    Layout.preferredWidth: menu.sideBySide ? menu.actionsWidth : menu.pickerWidth
                    Layout.alignment: Qt.AlignTop
                    columns: menu.sideBySide ? 1 : 2
                    columnSpacing: 0
                    rowSpacing: 0

                    MenuAction {
                        icon.name: "mail-reply-sender"
                        text: i18nc("@action:inmenu", "Reply")
                        onClicked: menu.run(() => root.replyRequested(root.eventId, root.fullSenderName, root.plainText))
                    }
                    MenuAction {
                        visible: root.canEdit
                        icon.name: "document-edit"
                        text: i18nc("@action:inmenu", "Edit")
                        onClicked: menu.run(() => root.editRequested(root.eventId))
                    }
                    MenuAction {
                        visible: menu.visible && root.eventId.startsWith("$") && root.account.canForward(root.timeline.roomId, root.eventId)
                        icon.name: "mail-forward"
                        text: i18nc("@action:inmenu", "Forward…")
                        onClicked: menu.run(() => applicationWindow().openForward(root.account, root.timeline.roomId, root.eventId,
                                                                                   root.fullSenderName + ": " + root.plainText))
                    }
                    MenuAction {
                        readonly property bool pinned: root.timeline.pinnedEventIds.includes(root.eventId)
                        visible: root.timeline.canPin && root.eventId.startsWith("$")
                        icon.name: pinned ? "window-unpin" : "pin"
                        text: pinned ? i18nc("@action:inmenu", "Unpin") : i18nc("@action:inmenu", "Pin")
                        onClicked: menu.run(() => root.timeline.setPinned(root.eventId, !pinned))
                    }
                    MenuAction {
                        icon.name: "edit-copy"
                        text: i18nc("@action:inmenu", "Copy Text")
                        enabled: root.plainText.length > 0
                        onClicked: menu.run(() => root.copyText())
                    }
                    MenuAction {
                        visible: root.eventId.startsWith("$")
                        icon.name: "code-context"
                        text: i18nc("@action:inmenu", "View Source")
                        onClicked: menu.run(() => root.viewSource())
                    }
                    MenuAction {
                        visible: root.timeline.threadRootId.length === 0
                        icon.name: "dialog-messages"
                        text: root.threadRoot.length > 0 ? i18nc("@action:inmenu", "Open Thread") : i18nc("@action:inmenu", "Reply in Thread")
                        onClicked: menu.run(() => root.threadRequested(root.threadRoot.length > 0 ? root.threadRoot : root.eventId))
                    }
                    MenuAction {
                        visible: root.edited
                        icon.name: "view-history"
                        text: i18nc("@action:inmenu", "View Edit History…")
                        onClicked: menu.run(() => root.openEditHistory())
                    }
                    MenuAction {
                        visible: root.mediaMxc.length > 0
                        icon.name: "document-save-as"
                        text: i18nc("@action:inmenu", "Save As…")
                        onClicked: menu.run(() => root.openSaveDialog())
                    }
                    MenuAction {
                        visible: root.offerContext
                        icon.name: "view-list-text"
                        text: i18nc("@action:inmenu", "Show Messages Around It")
                        onClicked: menu.run(() => root.contextRequested(root.eventId))
                    }
                    MenuAction {
                        visible: root.redacted
                        icon.name: root.viewingRedacted ? "view-hidden" : "view-visible"
                        text: root.viewingRedacted ? i18nc("@action:inmenu", "Hide Deleted Content") : i18nc("@action:inmenu", "View Deleted Content")
                        onClicked: menu.run(() => root.timeline.viewRedacted(root.eventId, !root.viewingRedacted))
                    }
                    Kirigami.Separator {
                        visible: deleteAction.visible
                        Layout.fillWidth: true
                        Layout.columnSpan: actions.columns
                        Layout.topMargin: Kirigami.Units.smallSpacing
                        Layout.bottomMargin: Kirigami.Units.smallSpacing
                    }
                    MenuAction {
                        id: deleteAction
                        visible: root.isOwn && root.kind !== "redacted"
                        destructive: true
                        icon.name: "edit-delete"
                        text: i18nc("@action:inmenu", "Delete")
                        onClicked: menu.run(() => root.timeline.redact(root.eventId))
                    }
                }
            }
        }
    }

    /** One of a message menu's actions: like a menu item, laid out in a grid. */
    component MenuAction: QQC2.ItemDelegate {
        id: action
        /** Drawn in the warning colour (deleting). */
        property bool destructive: false
        Layout.fillWidth: true
        Accessible.role: Accessible.MenuItem
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Icon {
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Kirigami.Units.iconSizes.small
                source: action.icon.name
                color: action.destructive ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                isMask: action.destructive
                opacity: action.enabled ? 1 : 0.5
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: action.text
                elide: Text.ElideRight
                color: action.destructive ? Kirigami.Theme.negativeTextColor : Kirigami.Theme.textColor
                opacity: action.enabled ? 1 : 0.5
            }
        }
    }
}
