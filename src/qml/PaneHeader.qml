// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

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
    /** The same as rich text, for its links and pills (needs account). */
    property string subtitleHtml: ""
    property Account account: null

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
            Layout.maximumWidth: Math.ceil(Math.max(heading.implicitWidth, bar.subtitle.length > 0 ? Math.min(subtitleLine.implicitWidth, bar.width * 0.5) : 0))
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
                Layout.maximumWidth: Math.ceil(subtitleLine.implicitWidth)
                visible: bar.subtitle.length > 0
                hoverEnabled: true
                Accessible.name: bar.subtitle
                onClicked: subtitlePopup.open()
                contentItem: Item {
                    id: subtitleLine
                    readonly property color textColor: Qt.alpha(Kirigami.Theme.textColor, subtitleButton.hovered || subtitleButton.visualFocus ? 1 : 0.7)
                    implicitWidth: pillLine.item ? pillLine.item.implicitWidth : subtitleLabel.implicitWidth
                    implicitHeight: subtitleLabel.implicitHeight
                    QQC2.Label {
                        id: subtitleLabel
                        anchors.fill: parent
                        visible: !pillLine.active
                        text: bar.subtitle.replace(/\s+/g, " ")
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        maximumLineCount: 1
                        font: Style.smallFont
                        color: subtitleLine.textColor
                    }
                    // With pills: a TextEdit, which can't elide. Cut, with an ellipsis after it.
                    Item {
                        anchors.fill: parent
                        // A pill at the start sticks out.
                        anchors.leftMargin: -Style.pillPadding
                        anchors.rightMargin: ellipsis.visible ? ellipsis.width : 0
                        clip: true
                        Loader {
                            id: pillLine
                            x: Style.pillPadding
                            active: bar.account !== null && Style.hasPills(bar.subtitleHtml)
                            sourceComponent: LinkedText {
                                account: bar.account
                                html: bar.subtitleHtml.replace(/<br>/g, " ")
                                wrapMode: TextEdit.NoWrap
                                font: Style.smallFont
                                color: subtitleLine.textColor
                                // Clicks are for the button: it shows all of it, with its links.
                                enabled: false
                            }
                        }
                    }
                    QQC2.Label {
                        id: ellipsis
                        anchors.right: parent.right
                        visible: pillLine.item !== null && Math.floor(pillLine.item.implicitWidth) > Math.ceil(subtitleLine.width)
                        text: "…"
                        font: Style.smallFont
                        color: subtitleLine.textColor
                    }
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
                        Loader {
                            id: fullSubtitle
                            readonly property bool rich: bar.account !== null && bar.subtitleHtml.length > 0
                            // Pills at the start of a line stick out: not cut off here.
                            x: rich ? Style.pillPadding : 0
                            width: parent.width - x
                            sourceComponent: rich ? richSubtitle : plainSubtitle
                            Component {
                                id: plainSubtitle
                                QQC2.Label {
                                    text: bar.subtitle
                                    textFormat: Text.PlainText
                                    wrapMode: Text.Wrap
                                }
                            }
                            Component {
                                id: richSubtitle
                                LinkedText {
                                    account: bar.account
                                    html: bar.subtitleHtml
                                    onLinkActivated: subtitlePopup.close()
                                }
                            }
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
