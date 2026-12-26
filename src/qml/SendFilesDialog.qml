// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * Files about to be sent (picked, dropped or pasted): a look at them, a caption, and for several
 * pictures or videos the choice of one gallery message.
 */
Kirigami.Dialog {
    id: dialog

    required property Account account
    required property string roomId
    property var files: []
    /** The message being replied to, if any. */
    property string replyTo: ""
    signal sent()

    readonly property bool galleryPossible: files.length > 1 && dialog.account.transfers.canBeGallery(files)
    readonly property bool asGallery: galleryPossible && gallerySwitch.checked && !spoilerSwitch.checked

    function openWith(urls, replyToEventId, captionText) {
        dialog.files = Array.from(urls)
        dialog.replyTo = replyToEventId || ""
        caption.text = captionText || ""
        gallerySwitch.checked = true
        spoilerSwitch.checked = false
        dialog.open()
        caption.forceActiveFocus()
    }

    function send() {
        dialog.account.transfers.sendFiles(dialog.roomId, dialog.files, caption.text, dialog.asGallery, dialog.replyTo,
                                           spoilerSwitch.visible && spoilerSwitch.checked)
        dialog.files = []
        dialog.close()
        dialog.sent()
    }

    title: dialog.files.length === 1 ? i18nc("@title:window", "Send File") : i18ncp("@title:window", "Send %1 File", "Send %1 Files", dialog.files.length)
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton

    customFooterActions: [
        Kirigami.Action {
            text: i18nc("@action:button", "Send")
            icon.name: "document-send"
            onTriggered: dialog.send()
        },
        Kirigami.Action {
            text: i18nc("@action:button", "Cancel")
            icon.name: "dialog-cancel"
            onTriggered: dialog.close()
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        GridLayout {
            Layout.fillWidth: true
            columns: dialog.files.length === 1 ? 1 : 3
            columnSpacing: Kirigami.Units.smallSpacing
            rowSpacing: Kirigami.Units.smallSpacing

            Repeater {
                model: dialog.files
                delegate: Rectangle {
                    id: preview
                    required property int index
                    required property url modelData
                    readonly property string mime: dialog.account.transfers.mimeType(modelData)
                    readonly property bool isImage: mime.startsWith("image/")
                    readonly property string fileName: decodeURIComponent(modelData.toString().split("/").pop())

                    Layout.fillWidth: true
                    Layout.preferredHeight: dialog.files.length === 1 ? Kirigami.Units.gridUnit * 12 : Kirigami.Units.gridUnit * 6
                    radius: Kirigami.Units.cornerRadius
                    color: Kirigami.Theme.alternateBackgroundColor

                    Image {
                        anchors.fill: parent
                        anchors.margins: 2
                        visible: preview.isImage
                        source: preview.isImage ? preview.modelData : ""
                        sourceSize.width: 512
                        sourceSize.height: 512
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                        autoTransform: true
                    }
                    ColumnLayout {
                        anchors.centerIn: parent
                        width: parent.width - Kirigami.Units.largeSpacing * 2
                        visible: !preview.isImage
                        Kirigami.Icon {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: Kirigami.Units.iconSizes.large
                            Layout.preferredHeight: Kirigami.Units.iconSizes.large
                            source: preview.mime.replace("/", "-")
                            fallback: "unknown"
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: preview.fileName
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideMiddle
                            font: Style.smallFont
                        }
                    }
                    QQC2.ToolButton {
                        anchors.top: parent.top
                        anchors.right: parent.right
                        visible: dialog.files.length > 1
                        icon.name: "edit-delete-remove"
                        text: i18nc("@action:button", "Leave Out")
                        display: QQC2.AbstractButton.IconOnly
                        onClicked: {
                            const remaining = dialog.files.slice()
                            remaining.splice(preview.index, 1)
                            dialog.files = remaining
                        }
                        QQC2.ToolTip.text: text
                        QQC2.ToolTip.visible: hovered
                    }
                }
            }
        }

        QQC2.Switch {
            id: gallerySwitch
            visible: dialog.galleryPossible
            // Spoilers go one message each: see MediaTransfers::sendFiles.
            enabled: !spoilerSwitch.checked
            text: i18nc("@option:check", "Send as one gallery")
            checked: true
        }

        QQC2.Switch {
            id: spoilerSwitch
            visible: dialog.files.some(file => /^(image|video)\//.test(dialog.account.transfers.mimeType(file)))
            text: i18nc("@option:check pictures or videos hidden until clicked", "Hide as a spoiler")
        }

        QQC2.TextField {
            id: caption
            Layout.fillWidth: true
            placeholderText: dialog.asGallery
                             ? i18nc("@info:placeholder", "Caption for the gallery (optional)")
                             : i18nc("@info:placeholder", "Caption (optional)")
            Accessible.name: i18nc("@label", "Caption")
            onAccepted: dialog.send()
        }
    }
}
