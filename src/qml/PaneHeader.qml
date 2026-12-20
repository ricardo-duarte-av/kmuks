// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

/**
 * The tool bar at the top of each column of the main view: the page's title and its actions, and
 * a back button when the page sits on top of another in the side panel. Every column's bar has
 * the same height, so they line up.
 */
QQC2.ToolBar {
    id: bar

    /** The page this bar belongs to: its title and actions are shown. */
    required property Kirigami.Page page
    /** Shown before the title (an avatar, say). */
    property alias leading: leadingHolder.data

    readonly property bool canGoBack: page.QQC2.StackView.view !== null && page.QQC2.StackView.index > 0

    implicitHeight: Kirigami.Units.gridUnit * 2 + Kirigami.Units.smallSpacing * 2
    leftPadding: Kirigami.Units.smallSpacing
    rightPadding: Kirigami.Units.smallSpacing
    topPadding: 0
    bottomPadding: 0
    position: QQC2.ToolBar.Header

    contentItem: RowLayout {
        spacing: Kirigami.Units.smallSpacing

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
            Layout.leftMargin: bar.canGoBack ? 0 : Kirigami.Units.smallSpacing
        }
        // As Kirigami's own page title: no wider than its text, elided when space is short; the
        // tool bar takes the rest (and moves actions to its overflow menu only when it must).
        Item {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.maximumWidth: implicitWidth
            Layout.leftMargin: bar.canGoBack || leadingHolder.visible ? 0 : Kirigami.Units.smallSpacing
            implicitWidth: Math.ceil(heading.implicitWidth)
            implicitHeight: Math.ceil(heading.implicitHeight)
            Kirigami.Heading {
                id: heading
                anchors.fill: parent
                level: 1
                text: bar.page.title
                textFormat: Text.PlainText
                elide: Text.ElideRight
                maximumLineCount: 1
            }
        }
        Kirigami.ActionToolBar {
            Layout.fillWidth: true
            Layout.fillHeight: true
            alignment: Qt.AlignRight
            actions: bar.page.actions
        }
    }
}
