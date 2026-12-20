// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/** A picture at full size: fitted to the window, zoomable with the wheel. */
Kirigami.Page {
    id: viewer

    required property Account account
    required property url source
    required property string mxc
    required property bool encrypted
    required property string fileName

    title: fileName
    padding: 0
    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false

    actions: [
        Kirigami.Action {
            icon.name: "zoom-fit-best"
            text: i18nc("@action:button", "Fit")
            onTriggered: flick.fit()
        },
        Kirigami.Action {
            icon.name: "document-open"
            text: i18nc("@action:button", "Open With Default App")
            onTriggered: viewer.account.transfers.open(viewer.mxc, viewer.encrypted, viewer.fileName)
        },
        Kirigami.Action {
            icon.name: "document-save-as"
            text: i18nc("@action:button", "Save As…")
            onTriggered: saveDialog.open()
        },
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            shortcut: StandardKey.Cancel
            onTriggered: applicationWindow().pageStack.layers.pop()
        }
    ]

    Dialogs.FileDialog {
        id: saveDialog
        fileMode: Dialogs.FileDialog.SaveFile
        selectedFile: viewer.fileName
        onAccepted: viewer.account.transfers.save(viewer.mxc, viewer.encrypted, selectedFile)
    }

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: Math.max(width, picture.width * picture.scale)
        contentHeight: Math.max(height, picture.height * picture.scale)
        boundsBehavior: Flickable.StopAtBounds

        function fit() {
            if (picture.implicitWidth > 0 && picture.implicitHeight > 0) {
                picture.scale = Math.min(1, width / picture.implicitWidth, height / picture.implicitHeight)
            }
            contentX = 0
            contentY = 0
        }

        Image {
            id: picture
            source: viewer.source
            asynchronous: true
            transformOrigin: Item.TopLeft
            x: Math.max(0, (flick.width - width * scale) / 2)
            y: Math.max(0, (flick.height - height * scale) / 2)
            onStatusChanged: if (status === Image.Ready) flick.fit()
            Accessible.name: viewer.fileName
        }

        QQC2.BusyIndicator {
            anchors.centerIn: parent
            running: picture.status === Image.Loading
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            visible: picture.status === Image.Error
            icon.name: "image-missing"
            text: i18nc("@info", "Could not load the picture")
            explanation: picture.errorString !== undefined ? picture.errorString : ""
        }

        WheelHandler {
            acceptedModifiers: Qt.ControlModifier | Qt.NoModifier
            onWheel: event => {
                const factor = event.angleDelta.y > 0 ? 1.15 : 1 / 1.15
                picture.scale = Math.max(0.05, Math.min(10, picture.scale * factor))
                event.accepted = true
            }
        }
        TapHandler {
            onDoubleTapped: picture.scale === 1 ? flick.fit() : picture.scale = 1
        }
    }

    Connections {
        target: viewer.account.transfers
        function onFinished(transferId, error) {
            if (error.length > 0) {
                applicationWindow().showPassiveNotification(error)
            }
        }
    }
}
