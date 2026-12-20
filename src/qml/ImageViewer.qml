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
            icon.name: "object-rotate-left"
            text: i18nc("@action:button", "Rotate Left")
            displayHint: Kirigami.DisplayHint.IconOnly
            shortcut: "Ctrl+L"
            onTriggered: { flick.angle = (flick.angle + 270) % 360; flick.fit() }
        },
        Kirigami.Action {
            icon.name: "object-rotate-right"
            text: i18nc("@action:button", "Rotate Right")
            displayHint: Kirigami.DisplayHint.IconOnly
            shortcut: "Ctrl+R"
            onTriggered: { flick.angle = (flick.angle + 90) % 360; flick.fit() }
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
        contentWidth: Math.max(width, frame.width)
        contentHeight: Math.max(height, frame.height)
        boundsBehavior: Flickable.StopAtBounds

        /** Zoom factor and rotation (a multiple of 90 degrees) of the picture. */
        property real zoom: 1
        property int angle: 0
        readonly property bool sideways: angle % 180 !== 0
        // The picture's size as shown, before zooming.
        readonly property real shownWidth: sideways ? picture.implicitHeight : picture.implicitWidth
        readonly property real shownHeight: sideways ? picture.implicitWidth : picture.implicitHeight

        function fit() {
            if (shownWidth > 0 && shownHeight > 0) {
                zoom = Math.min(1, width / shownWidth, height / shownHeight)
            }
            contentX = 0
            contentY = 0
        }

        // The rotated, zoomed picture's bounding box, centred while smaller than the view.
        Item {
            id: frame
            width: flick.shownWidth * flick.zoom
            height: flick.shownHeight * flick.zoom
            x: Math.max(0, (flick.width - width) / 2)
            y: Math.max(0, (flick.height - height) / 2)

            Image {
                id: picture
                anchors.centerIn: parent
                width: implicitWidth
                height: implicitHeight
                source: viewer.source
                asynchronous: true
                scale: flick.zoom
                rotation: flick.angle
                transformOrigin: Item.Center
                smooth: true
                mipmap: flick.zoom < 1
                onStatusChanged: if (status === Image.Ready) flick.fit()
                Accessible.name: viewer.fileName
            }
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
                flick.zoom = Math.max(0.05, Math.min(10, flick.zoom * factor))
                event.accepted = true
            }
        }
        TapHandler {
            onDoubleTapped: flick.zoom === 1 ? flick.fit() : flick.zoom = 1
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
