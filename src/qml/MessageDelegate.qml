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
    required property string localId
    required property string decryptionError
    required property string mediaMxc
    required property bool mediaEncrypted
    required property url thumbnailUrl
    required property string duration

    required property bool canEdit
    required property var readBy
    required property bool unreadMarker

    signal replyRequested(string eventId, string senderName, string text)
    signal editRequested(string eventId)

    readonly property bool isState: kind === "state"
    readonly property bool isMedia: kind === "image" || kind === "sticker"
    readonly property bool isAttachment: kind === "file" || kind === "video" || kind === "audio"
    readonly property real avatarSize: Kirigami.Units.iconSizes.medium
    readonly property var senderColors: ["#e0457b", "#2e86de", "#20bf6b", "#a55eea", "#fa8231",
                                         "#0fb9b1", "#eb3b5a", "#3867d6", "#8854d0", "#f7b731"]

    topPadding: showHeader && !isState ? Kirigami.Units.largeSpacing : 1
    bottomPadding: 1
    leftPadding: Kirigami.Units.largeSpacing
    rightPadding: Kirigami.Units.largeSpacing

    hoverEnabled: true
    background: Rectangle {
        color: Kirigami.Theme.hoverColor
        opacity: root.hovered && !root.isState ? 0.15 : 0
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

    Connections {
        target: root.account.transfers
        function onFinished(transferId, error) {
            if (transferId === openBusy.transferId) {
                openBusy.transferId = ""
                if (error.length > 0) {
                    applicationWindow().showPassiveNotification(i18nc("@info", "Could not open %1: %2", root.fileName, error))
                }
            }
        }
    }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        // Day separator, between this message and the older one above it.
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: Kirigami.Units.largeSpacing
            visible: root.dayLabel.length > 0
            Kirigami.Separator { Layout.fillWidth: true }
            QQC2.Label {
                text: root.dayLabel
                font: Kirigami.Theme.smallFont
                opacity: 0.7
            }
            Kirigami.Separator { Layout.fillWidth: true }
        }

        // State changes: one centred line.
        QQC2.Label {
            Layout.fillWidth: true
            Layout.leftMargin: root.avatarSize + Kirigami.Units.largeSpacing
            visible: root.isState
            text: root.plainText
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            font: Kirigami.Theme.smallFont
            opacity: 0.7
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !root.isState
            spacing: Kirigami.Units.largeSpacing

            Item {
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: root.avatarSize
                Layout.preferredHeight: root.showHeader ? root.avatarSize : 1

                Components.Avatar {
                    anchors.fill: parent
                    visible: root.showHeader
                    name: root.senderName
                    source: root.senderAvatar
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing

                RowLayout {
                    id: header
                    Layout.fillWidth: true
                    visible: root.showHeader
                    // Its full width, unless that leaves no room for the time.
                    QQC2.Label {
                        text: root.senderName
                        textFormat: Text.PlainText
                        font.bold: true
                        color: root.senderColors[root.senderColor]
                        elide: Text.ElideRight
                        Layout.maximumWidth: Math.max(0, header.width - timeLabel.implicitWidth - header.spacing)
                    }
                    QQC2.Label {
                        id: timeLabel
                        text: root.timeText
                        font: Kirigami.Theme.smallFont
                        opacity: 0.6
                    }
                    Item { Layout.fillWidth: true }
                }

                // Quoted message this one replies to.
                QQC2.AbstractButton {
                    Layout.fillWidth: true
                    visible: root.replyToEventId.length > 0
                    onClicked: {
                        const row = root.timeline.indexOfEvent(root.replyToEventId)
                        if (row >= 0) {
                            root.ListView.view.positionViewAtIndex(row, ListView.Center)
                        }
                    }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        Rectangle {
                            Layout.fillHeight: true
                            Layout.preferredWidth: 3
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
                                font: Kirigami.Theme.smallFont
                                elide: Text.ElideRight
                                maximumLineCount: 2
                                wrapMode: Text.Wrap
                                opacity: 0.8
                            }
                        }
                    }
                }

                // Text body (for media, the caption).
                RowLayout {
                    Layout.fillWidth: true
                    visible: root.text.length > 0
                    spacing: Kirigami.Units.smallSpacing

                    TextEdit {
                        id: body
                        Layout.fillWidth: true
                        text: (root.kind === "emote" ? "* " + root.senderName.replace(/&/g, "&amp;").replace(/</g, "&lt;") + " " + root.text
                                                     : root.text)
                              + (root.edited ? " <span style=\"color: " + Kirigami.Theme.disabledTextColor + "; font-size: small\">"
                                               + i18nc("@info a message was edited", "(edited)") + "</span>" : "")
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
                        onLinkActivated: link => Qt.openUrlExternally(link)
                        HoverHandler {
                            cursorShape: body.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.IBeamCursor
                        }
                    }
                    QQC2.Label {
                        Layout.alignment: Qt.AlignTop
                        visible: !root.showHeader && root.hovered
                        text: root.timeText
                        font: Kirigami.Theme.smallFont
                        opacity: 0.6
                    }
                }

                // Pictures and stickers.
                Image {
                    id: picture
                    readonly property real maxWidth: Math.min(Kirigami.Units.gridUnit * (root.kind === "sticker" ? 10 : 20),
                                                              root.availableWidth - root.avatarSize - Kirigami.Units.largeSpacing)
                    readonly property real aspect: root.mediaWidth > 0 && root.mediaHeight > 0 ? root.mediaHeight / root.mediaWidth : 0.75
                    visible: root.isMedia
                    Layout.preferredWidth: root.mediaWidth > 0 ? Math.min(root.mediaWidth, maxWidth) : maxWidth
                    Layout.preferredHeight: Math.min(Layout.preferredWidth * aspect, Kirigami.Units.gridUnit * 20)
                    source: root.isMedia ? root.mediaUrl : ""
                    sourceSize.width: Layout.preferredWidth * Screen.devicePixelRatio
                    fillMode: Image.PreserveAspectFit
                    horizontalAlignment: Image.AlignLeft
                    asynchronous: true
                    Accessible.role: Accessible.Graphic
                    Accessible.name: root.fileName
                    Accessible.onPressAction: openViewer()

                    function openViewer() {
                        if (root.kind !== "image") {
                            return
                        }
                        applicationWindow().pageStack.layers.push(Qt.resolvedUrl("ImageViewer.qml"), {
                            account: root.account,
                            source: root.mediaUrl,
                            mxc: root.mediaMxc,
                            encrypted: root.mediaEncrypted,
                            fileName: root.fileName
                        })
                    }

                    TapHandler {
                        enabled: root.kind === "image" && picture.status === Image.Ready
                        onTapped: picture.openViewer()
                    }
                    HoverHandler {
                        cursorShape: root.kind === "image" ? Qt.PointingHandCursor : Qt.ArrowCursor
                    }

                    Rectangle {
                        anchors.fill: parent
                        visible: picture.status !== Image.Ready
                        color: Kirigami.Theme.alternateBackgroundColor
                        radius: Kirigami.Units.cornerRadius
                        QQC2.BusyIndicator {
                            anchors.centerIn: parent
                            running: picture.status === Image.Loading
                            visible: running
                        }
                        Kirigami.Icon {
                            anchors.centerIn: parent
                            visible: picture.status === Image.Error
                            source: "image-missing"
                        }
                    }
                }

                // Files, videos and sound: what it is, and ways to get at it.
                QQC2.Control {
                    Layout.fillWidth: true
                    Layout.maximumWidth: Kirigami.Units.gridUnit * 24
                    visible: root.isAttachment
                    padding: Kirigami.Units.smallSpacing
                    background: Rectangle {
                        color: Kirigami.Theme.alternateBackgroundColor
                        radius: Kirigami.Units.cornerRadius
                    }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing

                        Item {
                            Layout.preferredWidth: root.kind === "video" && root.thumbnailUrl.toString().length > 0 ? Kirigami.Units.gridUnit * 6 : Kirigami.Units.iconSizes.medium
                            Layout.preferredHeight: root.kind === "video" && root.thumbnailUrl.toString().length > 0 ? Kirigami.Units.gridUnit * 4 : Kirigami.Units.iconSizes.medium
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
                                font: Kirigami.Theme.smallFont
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
                                openBusy.transferId = root.account.transfers.open(root.mediaMxc, root.mediaEncrypted, root.fileName)
                            }
                            QQC2.ToolTip.text: text
                            QQC2.ToolTip.visible: hovered
                            QQC2.BusyIndicator {
                                id: openBusy
                                property string transferId
                                anchors.fill: parent
                                running: transferId.length > 0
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

                // Reactions.
                Flow {
                    Layout.fillWidth: true
                    visible: root.reactions.length > 0
                    spacing: Kirigami.Units.smallSpacing
                    Repeater {
                        model: root.reactions
                        delegate: QQC2.Button {
                            required property var modelData
                            flat: false
                            checkable: false
                            highlighted: modelData.own
                            padding: Kirigami.Units.smallSpacing
                            text: modelData.imageUrl.toString().length > 0 ? modelData.count : modelData.key + " " + modelData.count
                            icon.source: modelData.imageUrl
                            onClicked: root.timeline.react(root.eventId, modelData.key)
                            QQC2.ToolTip.text: modelData.key
                            QQC2.ToolTip.visible: hovered && modelData.imageUrl.toString().length > 0
                        }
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
                        font: Kirigami.Theme.smallFont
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
        }

        // Who has read up to here.
        Row {
            Layout.alignment: Qt.AlignRight
            visible: root.readBy.length > 0
            spacing: -Kirigami.Units.smallSpacing
            Repeater {
                model: root.readBy.slice(0, 5)
                delegate: Components.Avatar {
                    required property var modelData
                    width: Kirigami.Units.iconSizes.small
                    height: width
                    name: modelData.name
                    source: modelData.avatar
                }
            }
            QQC2.Label {
                visible: root.readBy.length > 5
                leftPadding: Kirigami.Units.smallSpacing
                text: "+" + (root.readBy.length - 5)
                font: Kirigami.Theme.smallFont
                opacity: 0.7
            }
            HoverHandler {
                id: readByHover
            }
            QQC2.ToolTip.visible: readByHover.hovered
            QQC2.ToolTip.text: i18nc("@info:tooltip", "Read by %1", root.readBy.map(user => user.name).join(", "))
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
                font: Kirigami.Theme.smallFont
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
        enabled: !root.isState && root.eventId.startsWith("$")
        onTapped: menu.popup()
    }

    QQC2.Menu {
        id: menu

        QQC2.MenuItem {
            icon.name: "mail-reply-sender"
            text: i18nc("@action:inmenu", "Reply")
            onTriggered: root.replyRequested(root.eventId, root.senderName, root.plainText)
        }
        QQC2.MenuItem {
            visible: root.canEdit
            height: visible ? implicitHeight : 0
            icon.name: "document-edit"
            text: i18nc("@action:inmenu", "Edit")
            onTriggered: root.editRequested(root.eventId)
        }
        QQC2.Menu {
            title: i18nc("@action:inmenu", "React")
            icon.name: "smiley"
            Repeater {
                model: ["👍", "❤️", "😂", "😮", "😢", "🎉"]
                delegate: QQC2.MenuItem {
                    required property string modelData
                    text: modelData
                    onTriggered: root.timeline.react(root.eventId, modelData)
                }
            }
        }
        QQC2.MenuItem {
            visible: root.mediaMxc.length > 0
            height: visible ? implicitHeight : 0
            icon.name: "document-save-as"
            text: i18nc("@action:inmenu", "Save As…")
            onTriggered: root.openSaveDialog()
        }
        QQC2.MenuItem {
            icon.name: "edit-copy"
            text: i18nc("@action:inmenu", "Copy Text")
            enabled: root.plainText.length > 0
            onTriggered: root.copyText()
        }
        QQC2.MenuSeparator {
            visible: root.isOwn
        }
        QQC2.MenuItem {
            visible: root.isOwn && root.kind !== "redacted"
            height: visible ? implicitHeight : 0
            icon.name: "edit-delete"
            text: i18nc("@action:inmenu", "Delete")
            onTriggered: root.timeline.redact(root.eventId)
        }
    }
}
