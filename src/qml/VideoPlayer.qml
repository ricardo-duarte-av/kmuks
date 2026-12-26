// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import QtMultimedia
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * A video in the timeline: its thumbnail (or blurhash) until played, then the video with simple
 * controls. A GIF-like video (bridged GIFs) loops without sound, by itself if @p autoplay.
 */
Item {
    id: player

    required property Account account
    required property string mxc
    required property bool encrypted
    required property string fileName
    property url thumbnailUrl
    property url blurhashUrl
    property int mediaWidth: 0
    property int mediaHeight: 0
    property string durationText: ""
    property bool gifLike: false
    property bool autoplay: false
    /** gomuks' show_media_previews: the thumbnail waits for a click if false. */
    property bool revealed: true
    /** Why it is hidden (a spoiler, say): shown until revealed. */
    property string warning: ""
    signal revealRequested()
    property real maxWidth: Kirigami.Units.gridUnit * 20

    readonly property real aspect: mediaWidth > 0 && mediaHeight > 0 ? mediaHeight / mediaWidth : 9 / 16
    implicitWidth: mediaWidth > 0 ? Math.min(mediaWidth, maxWidth) : maxWidth
    implicitHeight: Math.min(implicitWidth * aspect, maxWidth * 1.25)

    property string fetchId: ""
    property url localFile
    readonly property bool loading: fetchId.length > 0 && localFile.toString().length === 0
    property bool wantPlay: false
    property string error: ""

    function play() {
        player.revealRequested()
        player.wantPlay = true
        if (player.localFile.toString().length > 0) {
            media.play()
        } else if (player.fetchId.length === 0) {
            player.fetchId = player.account.transfers.fetch(player.mxc, player.encrypted, player.fileName)
        }
    }

    function autoStart() {
        if (player.gifLike && player.autoplay && player.revealed) {
            player.play()
        }
    }
    Component.onCompleted: player.autoStart()
    // The list reuses its messages for others: nothing of the last video stays.
    onMxcChanged: {
        media.stop()
        player.wantPlay = false
        player.localFile = ""
        player.fetchId = ""
        player.error = ""
        Qt.callLater(player.autoStart)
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
            if (player.wantPlay) {
                media.play()
            }
        }
    }

    MediaPlayer {
        id: media
        source: player.localFile
        loops: player.gifLike ? MediaPlayer.Infinite : 1
        audioOutput: player.gifLike ? null : audio
        videoOutput: output
        onErrorOccurred: (error, errorString) => player.error = errorString
    }
    AudioOutput {
        id: audio
    }

    Rectangle {
        anchors.fill: parent
        color: "black"
        radius: Kirigami.Units.cornerRadius
    }
    Image {
        anchors.fill: parent
        visible: media.playbackState === MediaPlayer.StoppedState && thumb.status !== Image.Ready
        source: player.blurhashUrl
        fillMode: Image.Stretch
    }
    Image {
        id: thumb
        anchors.fill: parent
        visible: media.playbackState === MediaPlayer.StoppedState
        source: player.revealed ? player.thumbnailUrl : ""
        fillMode: Image.PreserveAspectFit
        asynchronous: true
    }
    VideoOutput {
        id: output
        anchors.fill: parent
        visible: media.playbackState !== MediaPlayer.StoppedState
        fillMode: VideoOutput.PreserveAspectFit
    }

    // Play in the middle while stopped.
    QQC2.RoundButton {
        anchors.centerIn: parent
        visible: media.playbackState !== MediaPlayer.PlayingState && !player.loading
        width: Kirigami.Units.gridUnit * 3
        height: width
        icon.name: player.error.length > 0 ? "dialog-error" : "media-playback-start"
        icon.width: Kirigami.Units.iconSizes.medium
        icon.height: Kirigami.Units.iconSizes.medium
        text: i18nc("@action:button", "Play")
        display: QQC2.AbstractButton.IconOnly
        onClicked: player.play()
        QQC2.ToolTip.text: player.error.length > 0 ? player.error : text
        QQC2.ToolTip.visible: hovered
    }
    QQC2.Label {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Kirigami.Units.largeSpacing
        visible: !player.revealed && player.warning.length > 0
        text: player.warning
        textFormat: Text.PlainText
        horizontalAlignment: Text.AlignHCenter
        elide: Text.ElideRight
        color: "white"
        style: Text.Outline
        styleColor: "black"
        font.bold: true
    }
    QQC2.BusyIndicator {
        anchors.centerIn: parent
        running: player.loading
        visible: running
    }
    QQC2.Label {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: Kirigami.Units.smallSpacing
        visible: media.playbackState === MediaPlayer.StoppedState
        text: player.gifLike ? "GIF" : player.durationText
        color: "white"
        style: Text.Outline
        styleColor: "black"
        font: Style.smallFont
    }

    // Controls over the bottom, while playing (not for GIFs).
    TapHandler {
        enabled: media.playbackState !== MediaPlayer.StoppedState
        onTapped: media.playbackState === MediaPlayer.PlayingState ? media.pause() : media.play()
    }
    HoverHandler {
        id: hover
    }
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: controls.implicitHeight + Kirigami.Units.smallSpacing * 2
        visible: !player.gifLike && media.playbackState !== MediaPlayer.StoppedState
                 && (hover.hovered || media.playbackState === MediaPlayer.PausedState)
        color: Qt.rgba(0, 0, 0, 0.6)

        RowLayout {
            id: controls
            anchors.fill: parent
            anchors.margins: Kirigami.Units.smallSpacing
            spacing: Kirigami.Units.smallSpacing

            QQC2.ToolButton {
                icon.name: media.playbackState === MediaPlayer.PlayingState ? "media-playback-pause" : "media-playback-start"
                icon.color: "white"
                text: media.playbackState === MediaPlayer.PlayingState ? i18nc("@action:button", "Pause") : i18nc("@action:button", "Play")
                display: QQC2.AbstractButton.IconOnly
                onClicked: media.playbackState === MediaPlayer.PlayingState ? media.pause() : media.play()
            }
            QQC2.Slider {
                Layout.fillWidth: true
                from: 0
                to: Math.max(media.duration, 1)
                value: media.position
                enabled: media.seekable
                onMoved: media.position = value
            }
            QQC2.Label {
                text: player.timeText(media.position) + " / " + player.timeText(media.duration)
                color: "white"
                font: Style.smallFont
            }
            QQC2.ToolButton {
                icon.name: audio.muted ? "audio-volume-muted" : "audio-volume-high"
                icon.color: "white"
                text: audio.muted ? i18nc("@action:button", "Unmute") : i18nc("@action:button", "Mute")
                display: QQC2.AbstractButton.IconOnly
                onClicked: audio.muted = !audio.muted
            }
            QQC2.ToolButton {
                icon.name: "document-open"
                icon.color: "white"
                text: i18nc("@action:button", "Open in Another Program")
                display: QQC2.AbstractButton.IconOnly
                onClicked: {
                    media.pause()
                    Qt.openUrlExternally(player.localFile)
                }
                QQC2.ToolTip.text: text
                QQC2.ToolTip.visible: hovered
            }
        }
    }

    function timeText(ms) {
        const seconds = Math.floor(ms / 1000)
        return Math.floor(seconds / 60) + ":" + String(seconds % 60).padStart(2, "0")
    }
}
