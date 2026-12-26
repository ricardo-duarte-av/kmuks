// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

/**
 * The top of each panel of the main view: the page's title and its actions, and a back button when
 * the page sits on top of another in the side panel. Every panel's has the same height, so they
 * line up. No strip or line of its own: it is part of the panel.
 */
QQC2.Control {
    id: bar

    /** The page this bar belongs to: its title and actions are shown. */
    required property Kirigami.Page page
    /** Shown before the title (an avatar, say). */
    property alias leading: leadingHolder.data
    /** A line under the title, if any; clicking it shows all of it. */
    property string subtitle: ""

    readonly property bool canGoBack: page.QQC2.StackView.view !== null && page.QQC2.StackView.index > 0

    implicitHeight: Style.headerHeight
    leftPadding: canGoBack ? Kirigami.Units.smallSpacing : Kirigami.Units.largeSpacing + Kirigami.Units.smallSpacing
    rightPadding: Kirigami.Units.smallSpacing
    topPadding: 0
    bottomPadding: 0
    background: null

    contentItem: RowLayout {
        spacing: Kirigami.Units.largeSpacing

        QQC2.ToolButton {
            visible: bar.canGoBack
            icon.name: "go-previous"
            text: i18nc("@action:button", "Back")
            display: QQC2.AbstractButton.IconOnly
            onClicked: bar.page.QQC2.StackView.view.pop()
            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
        Item {
            id: leadingHolder
            visible: children.length > 0
            Layout.preferredWidth: childrenRect.width
            Layout.preferredHeight: childrenRect.height
        }
        // As Kirigami's own page title: no wider than its text, elided when space is short; the
        // tool bar takes the rest (and moves actions to its overflow menu only when it must).
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredWidth: Layout.maximumWidth
            Layout.maximumWidth: Math.ceil(Math.max(heading.implicitWidth, bar.subtitle.length > 0 ? Math.min(subtitleLabel.implicitWidth, bar.width * 0.5) : 0))
            spacing: 0
            Kirigami.Heading {
                id: heading
                Layout.fillWidth: true
                level: 2
                type: Kirigami.Heading.Type.Primary
                text: bar.page.title
                textFormat: Text.PlainText
                elide: Text.ElideRight
                maximumLineCount: 1
            }
            QQC2.AbstractButton {
                id: subtitleButton
                Layout.fillWidth: true
                Layout.maximumWidth: Math.ceil(subtitleLabel.implicitWidth)
                visible: bar.subtitle.length > 0
                hoverEnabled: true
                Accessible.name: bar.subtitle
                onClicked: subtitlePopup.open()
                contentItem: QQC2.Label {
                    id: subtitleLabel
                    text: bar.subtitle.replace(/\s+/g, " ")
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    font: Style.smallFont
                    opacity: subtitleButton.hovered || subtitleButton.visualFocus ? 1 : 0.7
                }
                HoverHandler {
                    cursorShape: Qt.PointingHandCursor
                }
                QQC2.Popup {
                    id: subtitlePopup
                    focus: true
                    y: parent.height + Kirigami.Units.smallSpacing
                    width: Math.min(bar.width - Kirigami.Units.gridUnit * 4, Kirigami.Units.gridUnit * 30)
                    padding: Kirigami.Units.largeSpacing
                    contentItem: QQC2.ScrollView {
                        implicitHeight: Math.min(fullSubtitle.implicitHeight, Kirigami.Units.gridUnit * 16)
                        contentWidth: availableWidth
                        QQC2.Label {
                            id: fullSubtitle
                            width: parent.width
                            text: bar.subtitle
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
        Kirigami.ActionToolBar {
            Layout.fillWidth: true
            // The buttons that must stay (and the overflow menu's) come before the whole title.
            readonly property int keptCount: Array.from(bar.page.actions).filter(a => a.visible && (a.displayHint & Kirigami.DisplayHint.KeepVisible)).length
            Layout.minimumWidth: keptCount > 0 ? (keptCount + 1) * (Kirigami.Units.gridUnit * 2 + Kirigami.Units.smallSpacing) : 0
            Layout.fillHeight: true
            alignment: Qt.AlignRight
            actions: bar.page.actions
        }
    }
}
