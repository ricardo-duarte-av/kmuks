// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * A room's state events, for those who want to look under the hood: grouped by type, filtered as
 * one types; each opens in the source window.
 */
Kirigami.ScrollablePage {
    id: page

    required property Account account
    required property string roomId

    title: i18nc("@title", "Room State")
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    header: ColumnLayout {
        spacing: 0
        PaneHeader {
            Layout.fillWidth: true
            page: page
        }
        Kirigami.SearchField {
            id: filter
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.smallSpacing
            placeholderText: i18nc("@info:placeholder", "Filter by type or key…")
            onTextChanged: page.refilter()
        }
    }

    readonly property RoomSettings settings: RoomSettings {
        account: page.account
        roomId: page.roomId
    }
    property var events: []
    function reload() {
        page.events = page.settings.stateEvents()
        refilter()
    }
    function refilter() {
        const words = filter.text.toLowerCase().split(/\s+/).filter(w => w.length > 0)
        shown.clear()
        for (const e of page.events) {
            if (words.every(w => (e.type + " " + e.stateKey).toLowerCase().includes(w))) {
                shown.append(e)
            }
        }
    }
    ListModel {
        id: shown
    }

    Component.onCompleted: {
        // Members' events too: the whole state.
        page.account.loadMembers(page.roomId)
        reload()
    }
    Connections {
        target: page.settings
        function onChanged() {
            page.reload()
        }
    }
    Timer {
        // Members arrive after loadMembers, which RoomSettings doesn't announce.
        interval: 1500
        running: true
        onTriggered: page.reload()
    }

    ListView {
        id: list
        model: shown
        currentIndex: -1
        section.property: "type"
        section.delegate: Kirigami.ListSectionHeader {
            required property string section
            width: ListView.view.width
            text: section
        }
        delegate: QQC2.ItemDelegate {
            id: row
            required property string type
            required property string stateKey
            required property string eventId
            required property string sender
            required property double timestamp
            width: ListView.view.width
            text: stateKey.length > 0 ? stateKey : i18nc("@item empty state key", "(no key)")
            Accessible.name: type + " " + text
            onClicked: {
                const component = Qt.createComponent("pt.aguiarvieira.kmuks", "EventSourceWindow")
                const window = component.createObject(null, {
                    account: page.account,
                    roomId: page.roomId,
                    eventId: row.eventId,
                    transientParent: applicationWindow()
                })
                window.closing.connect(() => Qt.callLater(() => window.destroy()))
                window.show()
            }
            contentItem: ColumnLayout {
                spacing: 0
                QQC2.Label {
                    Layout.fillWidth: true
                    text: row.text
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    font.italic: row.stateKey.length === 0
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    text: i18nc("@info state event sender, time", "%1 · %2", row.sender,
                                Qt.formatDateTime(new Date(row.timestamp), Qt.locale().dateTimeFormat(Locale.ShortFormat)))
                    textFormat: Text.PlainText
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                    elide: Text.ElideRight
                }
            }
        }
        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            width: parent.width - Kirigami.Units.gridUnit * 4
            visible: list.count === 0
            text: i18nc("@info", "No state events")
        }
    }
}
