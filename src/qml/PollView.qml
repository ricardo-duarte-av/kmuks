// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * A poll (MSC3381): the question, the answers to vote for, and the results once they may be
 * seen (an open poll that shows them, after voting; or an ended poll). The votes are the
 * poll's m.reference relations, fetched from gomuks.
 */
QQC2.Control {
    id: view

    required property Account account
    required property var timeline
    required property string roomId
    required property string eventId
    required property string sender
    /** {question, answers: [{id, text}], maxSelections, disclosed}. */
    required property var poll

    /** User ID → the answer IDs they chose. */
    property var votes: ({})
    property bool loaded: false
    property bool loading: false
    property bool ended: false
    property int requests: 0

    readonly property var ownVote: votes[account.userId] || []
    readonly property bool showResults: ended || (poll.disclosed && ownVote.length > 0)
    readonly property bool canEnd: !ended && sender === account.userId
    readonly property var counts: {
        const result = {}
        for (const user in votes) {
            for (const answer of votes[user]) {
                result[answer] = (result[answer] || 0) + 1
            }
        }
        return result
    }
    readonly property int voters: Object.keys(votes).filter(user => votes[user].length > 0).length
    readonly property int topCount: {
        let top = 0
        for (const answer in counts) {
            top = Math.max(top, counts[answer])
        }
        return top
    }

    function load() {
        if (view.eventId.length === 0 || !view.eventId.startsWith("$")) {
            return
        }
        view.loading = true
        const request = ++view.requests
        view.account.exec("get_related_events", { room_id: view.roomId, event_id: view.eventId, relation_type: "m.reference" }, false,
            (error, events) => {
                if (request !== view.requests) {
                    return
                }
                view.loading = false
                if (error || !Array.isArray(events)) {
                    console.warn("Could not load the poll's votes:", error, JSON.stringify(events))
                    return
                }
                const max = view.poll.maxSelections
                const sorted = events.slice().sort((a, b) => a.timestamp - b.timestamp)
                const typeOf = e => e.decrypted_type || e.type
                const end = sorted.find(e => (typeOf(e) === "org.matrix.msc3381.poll.end" || typeOf(e) === "m.poll.end") && e.sender === view.sender)
                const endTs = end ? end.timestamp : 0
                const collected = {}
                for (const e of sorted) {
                    const content = e.decrypted || e.content || {}
                    const response = content["org.matrix.msc3381.poll.response"] || content["m.selections"]
                    if (!response || (endTs > 0 && e.timestamp > endTs)) {
                        continue
                    }
                    const answers = Array.isArray(response.answers) ? response.answers : (Array.isArray(response) ? response : [])
                    collected[e.sender] = Array.from(new Set(answers.filter(a => typeof a === "string"))).slice(0, max)
                }
                view.votes = collected
                view.ended = endTs > 0
                view.loaded = true
            })
    }

    function vote(answerId) {
        if (view.ended) {
            return
        }
        let mine = view.ownVote.slice()
        if (mine.includes(answerId)) {
            mine = mine.filter(id => id !== answerId)
        } else {
            mine.push(answerId)
            if (mine.length > view.poll.maxSelections) {
                mine.splice(0, mine.length - view.poll.maxSelections)
            }
        }
        view.timeline.votePoll(view.eventId, mine)
        const updated = Object.assign({}, view.votes)
        updated[view.account.userId] = mine
        view.votes = updated
    }

    Component.onCompleted: load()
    // A local echo gets its event ID once sent; a recycled delegate shows another poll.
    onEventIdChanged: {
        view.votes = {}
        view.loaded = false
        view.ended = false
        load()
    }
    // Votes arrive as their own (hidden) events: look again now and then while open.
    Timer {
        interval: 30000
        repeat: true
        running: view.visible && view.loaded && !view.ended
        onTriggered: view.load()
    }

    padding: Kirigami.Units.largeSpacing
    background: Rectangle {
        color: Kirigami.Theme.alternateBackgroundColor
        radius: Kirigami.Units.cornerRadius
    }

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        RowLayout {
            Layout.fillWidth: true
            Kirigami.Icon {
                source: "office-chart-bar"
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Kirigami.Units.iconSizes.small
            }
            QQC2.Label {
                Layout.fillWidth: true
                text: view.poll.question
                font.bold: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
            }
        }

        Repeater {
            model: view.poll.answers
            delegate: QQC2.AbstractButton {
                id: answer
                required property var modelData
                readonly property bool chosen: view.ownVote.includes(modelData.id)
                readonly property int count: view.counts[modelData.id] || 0
                Layout.fillWidth: true
                hoverEnabled: !view.ended
                onClicked: view.vote(modelData.id)
                Accessible.name: modelData.text
                Accessible.checkable: true
                Accessible.checked: chosen
                padding: Kirigami.Units.smallSpacing
                background: Rectangle {
                    radius: Kirigami.Units.cornerRadius
                    color: answer.hovered ? Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.alternateBackgroundColor, Kirigami.Theme.highlightColor, 0.12) : "transparent"
                    border.color: answer.chosen ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                    border.width: 1
                    // The share of the votes, behind the text.
                    Rectangle {
                        visible: view.showResults && answer.count > 0
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        anchors.margins: 1
                        radius: parent.radius
                        width: (parent.width - 2) * (view.voters > 0 ? answer.count / view.voters : 0)
                        color: Kirigami.Theme.highlightColor
                        opacity: view.ended && answer.count === view.topCount ? 0.45 : 0.25
                    }
                }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.smallSpacing
                    // A round mark for one answer, a square one for several; filled when chosen.
                    Rectangle {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.small
                        Layout.preferredHeight: Kirigami.Units.iconSizes.small
                        radius: view.poll.maxSelections > 1 ? Kirigami.Units.cornerRadius / 2 : width / 2
                        color: "transparent"
                        border.width: 2
                        border.color: answer.chosen ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 4
                            radius: parent.radius / 2
                            visible: answer.chosen
                            color: Kirigami.Theme.highlightColor
                        }
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: answer.modelData.text
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        font.bold: view.ended && answer.count > 0 && answer.count === view.topCount
                    }
                    QQC2.Label {
                        visible: view.showResults
                        text: answer.count
                        opacity: 0.7
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            QQC2.Label {
                Layout.fillWidth: true
                text: {
                    if (!view.loaded) {
                        return view.loading ? i18nc("@info", "Loading votes…") : ""
                    }
                    const who = i18ncp("@info", "%1 vote", "%1 votes", view.voters)
                    if (view.ended) {
                        return i18nc("@info", "Poll ended · %1", who)
                    }
                    if (!view.poll.disclosed) {
                        return i18nc("@info", "%1 · results when the poll ends", who)
                    }
                    return view.ownVote.length > 0 ? who : i18nc("@info", "%1 · vote to see the results", who)
                }
                font: Kirigami.Theme.smallFont
                opacity: 0.7
                wrapMode: Text.Wrap
            }
            QQC2.Button {
                visible: view.canEnd
                text: i18nc("@action:button", "End Poll")
                icon.name: "process-stop"
                onClicked: {
                    view.timeline.endPoll(view.eventId)
                    view.ended = true
                }
            }
        }
    }
}
