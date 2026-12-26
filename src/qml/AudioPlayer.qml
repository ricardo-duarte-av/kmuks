// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import QtMultimedia
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/** Sound in the timeline: play/pause, the waveform (voice messages) or a slider, and the time. */
QQC2.Control {
    id: player

    required property Account account
    required property string mxc
    required property bool encrypted
    required property string fileName
    property bool voice: false
    /** Levels from 0 to 1. */
    property var waveform: []
    property string durationText: ""
    property string fileSize: ""

    property string fetchId: ""
    property url localFile
    readonly property bool loading: fetchId.length > 0 && localFile.toString().length === 0
    property string error: ""

    function toggle() {
        if (media.playbackState === MediaPlayer.PlayingState) {
            media.pause()
        } else if (player.localFile.toString().length > 0) {
            media.play()
        } else if (player.fetchId.length === 0) {
            player.error = ""
            player.fetchId = player.account.transfers.fetch(player.mxc, player.encrypted, player.fileName)
        }
    }

    Connections {
        target: player.account.transfers
        function onFetched(transferId, file, error) {
            if (transferId !== player.fetchId) {
                return
            }
            if (file.toString().length === 0) {
                player.error = error
                player.fetchId = ""
                return
            }
            player.localFile = file
            media.play()
        }
    }

    // The list reuses its messages for others: nothing of the last sound stays.
    onMxcChanged: {
        media.stop()
        player.localFile = ""
        player.fetchId = ""
        player.error = ""
    }

    MediaPlayer {
        id: media
        source: player.localFile
        audioOutput: AudioOutput {}
        onErrorOccurred: (error, errorString) => player.error = errorString
    }

    readonly property real progress: media.duration > 0 ? media.position / media.duration : 0

    padding: Kirigami.Units.smallSpacing
    background: Rectangle {
        color: Kirigami.Theme.alternateBackgroundColor
        radius: Style.rowRadius
    }

    contentItem: RowLayout {
        spacing: Kirigami.Units.smallSpacing

        QQC2.ToolButton {
            icon.name: player.error.length > 0 ? "dialog-error"
                     : media.playbackState === MediaPlayer.PlayingState ? "media-playback-pause" : "media-playback-start"
            text: media.playbackState === MediaPlayer.PlayingState ? i18nc("@action:button", "Pause") : i18nc("@action:button", "Play")
            display: QQC2.AbstractButton.IconOnly
            enabled: !player.loading
            onClicked: player.toggle()
            QQC2.ToolTip.text: player.error.length > 0 ? player.error : text
            QQC2.ToolTip.visible: hovered
            QQC2.BusyIndicator {
                anchors.fill: parent
                running: player.loading
                visible: running
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            QQC2.Label {
                Layout.fillWidth: true
                visible: !player.voice
                text: player.fileName
                textFormat: Text.PlainText
                elide: Text.ElideMiddle
            }

            // The waveform: bars, the played part in the highlight colour. Clicking seeks.
            Item {
                id: wave
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 1.6
                visible: player.waveform.length > 0
                readonly property int bars: Math.max(1, Math.floor(width / 4))

                Row {
                    anchors.fill: parent
                    spacing: 1
                    Repeater {
                        model: wave.visible ? wave.bars : 0
                        delegate: Rectangle {
                            required property int index
                            readonly property real level: {
                                const samples = player.waveform
                                const from = Math.floor(index * samples.length / wave.bars)
                                const to = Math.max(from + 1, Math.floor((index + 1) * samples.length / wave.bars))
                                let peak = 0
                                for (let i = from; i < to && i < samples.length; ++i) {
                                    peak = Math.max(peak, samples[i])
                                }
                                return peak
                            }
                            width: 3
                            height: Math.max(2, wave.height * level)
                            anchors.verticalCenter: parent.verticalCenter
                            radius: 1
                            color: (index + 0.5) / wave.bars <= player.progress ? Kirigami.Theme.highlightColor : Kirigami.Theme.disabledTextColor
                        }
                    }
                }
                TapHandler {
                    enabled: media.seekable
                    onTapped: eventPoint => media.position = media.duration * eventPoint.position.x / wave.width
                }
            }

            QQC2.Slider {
                Layout.fillWidth: true
                visible: player.waveform.length === 0
                from: 0
                to: Math.max(media.duration, 1)
                value: media.position
                enabled: media.seekable
                onMoved: media.position = value
            }
        }

        QQC2.Label {
            text: media.playbackState !== MediaPlayer.StoppedState ? player.timeText(media.position)
                : [player.durationText, player.voice ? "" : player.fileSize].filter(s => s.length > 0).join(" · ")
            font: Style.smallFont
            opacity: 0.7
        }
    }

    function timeText(ms) {
        const seconds = Math.floor(ms / 1000)
        return Math.floor(seconds / 60) + ":" + String(seconds % 60).padStart(2, "0")
    }
}
