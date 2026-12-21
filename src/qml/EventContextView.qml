// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/** The messages around one event (get_event_context), that event highlighted in the middle. */
MessageListView {
    id: contextList

    required property string roomId
    required property string eventId

    flashEventId: eventId
    messages: TimelineModel {
        id: around
        account: contextList.account
        roomId: contextList.roomId
        contextEventId: contextList.eventId
    }
    // The event in the middle, once its surroundings are in.
    onCountChanged: Qt.callLater(() => {
        const row = around.indexOfEvent(contextList.eventId)
        if (row >= 0) {
            contextList.positionViewAtIndex(row, ListView.Center)
        }
    })

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4
        visible: contextList.count === 0
        text: around.error.length > 0 ? around.error : i18nc("@info", "Loading the messages around it…")
    }
}
