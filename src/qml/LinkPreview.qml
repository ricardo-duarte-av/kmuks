// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

/**
 * A link's preview (com.beeper.linkpreviews): its site, title, description and picture.
 * Square pictures sit beside the text, others above it, as in gomuks web.
 */
QQC2.AbstractButton {
    id: card

    /** {url, title, description, siteName, imageUrl, imageWidth, imageHeight, blurhashUrl}. */
    required property var preview
    /** Whether the picture may load (show_media_previews); the blurhash otherwise. */
    property bool showImage: true
    /** Whether a button takes the preview out (in the composer). */
    property bool removable: false
    signal removeRequested()

    readonly property bool hasImage: preview.imageUrl.toString().length > 0
    readonly property real aspect: preview.imageWidth > 0 && preview.imageHeight > 0 ? preview.imageWidth / preview.imageHeight : 1.6
    /** Small: the picture always beside the text (in the composer). */
    property bool compact: false
    readonly property bool sideImage: hasImage && (compact || (aspect < 1.2 && aspect > 0.8))

    implicitWidth: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.smallSpacing
    hoverEnabled: true
    onClicked: applicationWindow().openLink(preview.url)
    Accessible.name: preview.title || preview.url
    QQC2.ToolTip.text: preview.url
    QQC2.ToolTip.visible: hovered
    QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay

    background: Rectangle {
        color: card.hovered ? Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.alternateBackgroundColor, Kirigami.Theme.highlightColor, 0.12)
                            : Kirigami.Theme.alternateBackgroundColor
        radius: Kirigami.Units.cornerRadius
        Rectangle {
            width: 3
            height: parent.height
            radius: 1
            color: Kirigami.Theme.highlightColor
        }
    }

    contentItem: GridLayout {
        columns: card.sideImage ? 2 : 1
        columnSpacing: Kirigami.Units.largeSpacing
        rowSpacing: Kirigami.Units.smallSpacing

        Image {
            id: picture
            visible: card.hasImage && !card.sideImage
            Layout.fillWidth: true
            Layout.preferredHeight: visible ? Math.min(Kirigami.Units.gridUnit * 12, width / card.aspect) : 0
            Layout.leftMargin: Kirigami.Units.smallSpacing
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            source: card.hasImage && !card.sideImage ? (card.showImage ? card.preview.imageUrl : card.preview.blurhashUrl) : ""
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.smallSpacing * 2
            spacing: 0
            RowLayout {
                Layout.fillWidth: true
                QQC2.Label {
                    Layout.fillWidth: true
                    opacity: text.length > 0 ? 0.7 : 0
                    text: card.preview.siteName
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    font: Kirigami.Theme.smallFont
                }
                QQC2.ToolButton {
                    visible: card.removable
                    icon.name: "edit-delete-remove"
                    text: i18nc("@action:button", "Remove Preview")
                    display: QQC2.AbstractButton.IconOnly
                    onClicked: card.removeRequested()
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: card.preview.title || card.preview.url
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                font.bold: true
                color: Kirigami.Theme.linkColor
            }
            QQC2.Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: card.preview.description
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: card.compact ? 1 : 3
                elide: Text.ElideRight
                font: Kirigami.Theme.smallFont
            }
        }

        Image {
            visible: card.sideImage
            Layout.preferredWidth: Kirigami.Units.gridUnit * (card.compact ? 3 : 4)
            Layout.preferredHeight: Kirigami.Units.gridUnit * (card.compact ? 3 : 4)
            Layout.alignment: Qt.AlignTop
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            source: card.sideImage ? (card.showImage ? card.preview.imageUrl : card.preview.blurhashUrl) : ""
        }
    }
}
