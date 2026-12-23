// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * A picture at full size: fitted to the window, zoomable with the wheel. Shown over the whole
 * window (Main.openImage), not as a page layer: a layer hides what is under it, and showing all
 * the rooms again on closing took the best part of a second with several side by side.
 */
Kirigami.Page {
    id: viewer

    signal closeRequested()

    required property Account account
    required property url source
    required property string mxc
    required property bool encrypted
    required property string fileName
    /** Shown while the picture loads: the timeline's thumbnail, or the blurhash. */
    property url previewSource: ""
    /** The picture's size from the event, so the preview takes its place from the start. */
    property int mediaWidth: 0
    property int mediaHeight: 0

    title: fileName
    padding: 0
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    header: PaneHeader {
        page: viewer
        leading: QQC2.ToolButton {
            icon.name: "go-previous"
            text: i18nc("@action:button", "Back")
            display: QQC2.AbstractButton.IconOnly
            onClicked: viewer.closeRequested()
            QQC2.ToolTip.text: text
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.delay: Kirigami.Units.toolTipDelay
        }
    }
    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false

    actions: [
        Kirigami.Action {
            icon.name: "zoom-in"
            text: i18nc("@action:button", "Zoom In")
            displayHint: Kirigami.DisplayHint.IconOnly
            shortcut: StandardKey.ZoomIn
            onTriggered: flick.zoomAt(flick.zoom * 1.25, flick.width / 2, flick.height / 2)
        },
        Kirigami.Action {
            icon.name: "zoom-out"
            text: i18nc("@action:button", "Zoom Out")
            displayHint: Kirigami.DisplayHint.IconOnly
            shortcut: StandardKey.ZoomOut
            onTriggered: flick.zoomAt(flick.zoom / 1.25, flick.width / 2, flick.height / 2)
        },
        Kirigami.Action {
            icon.name: "zoom-original"
            text: i18nc("@action:button", "Actual Size")
            displayHint: Kirigami.DisplayHint.IconOnly
            shortcut: "Ctrl+0"
            onTriggered: flick.zoomAt(1, flick.width / 2, flick.height / 2)
        },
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
            onTriggered: viewer.closeRequested()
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
        // Panned by the layer over it (the drag handler there), not by flicking.
        interactive: false
        readonly property bool pannable: contentWidth > width || contentHeight > height

        /** Zoom factor and rotation (a multiple of 90 degrees) of the picture. */
        property real zoom: 1
        property int angle: 0
        readonly property bool sideways: angle % 180 !== 0
        // The picture's size: the event's until the picture itself is in (then the preview's,
        // if the event didn't say).
        readonly property bool loaded: picture.status === Image.Ready
        readonly property real fullWidth: loaded ? picture.implicitWidth : (viewer.mediaWidth > 0 ? viewer.mediaWidth : preview.implicitWidth)
        readonly property real fullHeight: loaded ? picture.implicitHeight : (viewer.mediaHeight > 0 ? viewer.mediaHeight : preview.implicitHeight)
        // As shown, before zooming.
        readonly property real shownWidth: sideways ? fullHeight : fullWidth
        readonly property real shownHeight: sideways ? fullWidth : fullHeight
        /** Whether the picture is fitted to the view: it then follows the view's size. */
        property bool fitted: true
        onShownWidthChanged: if (fitted) fit()
        onWidthChanged: if (fitted) fit()
        onHeightChanged: if (fitted) fit()

        function fit() {
            if (shownWidth > 0 && shownHeight > 0) {
                zoom = Math.min(1, width / shownWidth, height / shownHeight)
            }
            contentX = 0
            contentY = 0
            fitted = true
        }

        /** Zooms to @p newZoom keeping the picture's point under (@p x, @p y) of the view where it is. */
        function zoomAt(newZoom, x, y) {
            newZoom = Math.max(0.05, Math.min(10, newZoom))
            if (frame.width <= 0 || frame.height <= 0) {
                return
            }
            const fx = (contentX + x - frame.x) / frame.width
            const fy = (contentY + y - frame.y) / frame.height
            zoom = newZoom
            fitted = false
            const newWidth = shownWidth * zoom
            const newHeight = shownHeight * zoom
            const frameX = Math.max(0, (width - newWidth) / 2)
            const frameY = Math.max(0, (height - newHeight) / 2)
            contentX = Math.max(0, Math.min(Math.max(width, newWidth) - width, fx * newWidth + frameX - x))
            contentY = Math.max(0, Math.min(Math.max(height, newHeight) - height, fy * newHeight + frameY - y))
        }

        // The rotated, zoomed picture's bounding box, centred while smaller than the view.
        Item {
            id: frame
            width: flick.shownWidth * flick.zoom
            height: flick.shownHeight * flick.zoom
            x: Math.max(0, (flick.width - width) / 2)
            y: Math.max(0, (flick.height - height) / 2)

            // The thumbnail (or blurhash) stretched to the picture's size until the picture is in.
            Image {
                id: preview
                anchors.centerIn: parent
                width: flick.fullWidth
                height: flick.fullHeight
                visible: !flick.loaded && picture.status !== Image.Error
                source: viewer.previewSource
                fillMode: Image.Stretch
                scale: flick.zoom
                rotation: flick.angle
                transformOrigin: Item.Center
                smooth: true
            }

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
                onStatusChanged: if (status === Image.Ready && flick.fitted) flick.fit()
                Accessible.name: viewer.fileName
            }
        }

        // Over the preview, so it's clear the real picture is still coming.
        QQC2.BusyIndicator {
            parent: flick
            anchors.centerIn: parent
            z: 1
            running: picture.status === Image.Loading
        }

        Kirigami.PlaceholderMessage {
            anchors.centerIn: parent
            visible: picture.status === Image.Error
            icon.name: "image-missing"
            text: i18nc("@info", "Could not load the picture")
            explanation: picture.errorString !== undefined ? picture.errorString : ""
        }

    }

    // Over the picture: the wheel zooms (the Flickable under it would take the wheel to scroll),
    // a double click goes between fitted and actual size. Dragging pans, through to the Flickable.
    Item {
        anchors.fill: flick
        WheelHandler {
            acceptedDevices: PointerDevice.AllDevices
            onWheel: event => {
                const steps = event.angleDelta.y / 120
                if (steps !== 0) {
                    flick.zoomAt(flick.zoom * Math.pow(1.15, steps), point.position.x, point.position.y)
                }
                event.accepted = true
            }
        }
        // Dragging moves a picture larger than the view.
        DragHandler {
            id: panHandler
            target: null
            enabled: flick.pannable
            cursorShape: active ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            property point start
            onActiveChanged: if (active) start = Qt.point(flick.contentX, flick.contentY)
            onTranslationChanged: {
                if (!active) {
                    return
                }
                flick.contentX = Math.max(0, Math.min(flick.contentWidth - flick.width, start.x - translation.x))
                flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, start.y - translation.y))
            }
        }
        HoverHandler {
            enabled: flick.pannable
            cursorShape: panHandler.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        }
        TapHandler {
            onDoubleTapped: (eventPoint) => {
                if (flick.fitted) {
                    flick.zoomAt(1, eventPoint.position.x, eventPoint.position.y)
                } else {
                    flick.fit()
                }
            }
        }
    }

    // The zoom: a slider (logarithmic, 5 % to 1000 %) and the value, editable.
    footer: QQC2.ToolBar {
        position: QQC2.ToolBar.Footer
        contentItem: RowLayout {
            spacing: Kirigami.Units.smallSpacing
            Item {
                Layout.fillWidth: true
            }
            QQC2.ToolButton {
                icon.name: "zoom-out"
                text: i18nc("@action:button", "Zoom Out")
                display: QQC2.AbstractButton.IconOnly
                onClicked: flick.zoomAt(flick.zoom / 1.25, flick.width / 2, flick.height / 2)
            }
            QQC2.Slider {
                id: zoomSlider
                Layout.preferredWidth: Kirigami.Units.gridUnit * 14
                readonly property real minZoom: 0.05
                readonly property real maxZoom: 10
                from: 0
                to: 1
                // Position = log(zoom), so each doubling takes the same length.
                value: Math.log(flick.zoom / minZoom) / Math.log(maxZoom / minZoom)
                onMoved: flick.zoomAt(minZoom * Math.pow(maxZoom / minZoom, value), flick.width / 2, flick.height / 2)
                Accessible.name: i18nc("@label:slider", "Zoom")
            }
            QQC2.ToolButton {
                icon.name: "zoom-in"
                text: i18nc("@action:button", "Zoom In")
                display: QQC2.AbstractButton.IconOnly
                onClicked: flick.zoomAt(flick.zoom * 1.25, flick.width / 2, flick.height / 2)
            }
            QQC2.TextField {
                id: zoomField
                Layout.preferredWidth: Kirigami.Units.gridUnit * 4
                horizontalAlignment: TextInput.AlignRight
                validator: DoubleValidator {
                    bottom: 5
                    top: 1000
                    decimals: 1
                    notation: DoubleValidator.StandardNotation
                }
                // Follows the zoom unless being edited.
                text: Math.round(flick.zoom * 100).toString()
                onActiveFocusChanged: if (!activeFocus) text = Qt.binding(() => Math.round(flick.zoom * 100).toString())
                onAccepted: {
                    const percent = Number.fromLocaleString(Qt.locale(), text)
                    if (!isNaN(percent)) {
                        flick.zoomAt(percent / 100, flick.width / 2, flick.height / 2)
                    }
                    text = Qt.binding(() => Math.round(flick.zoom * 100).toString())
                    flick.forceActiveFocus()
                }
                Accessible.name: i18nc("@label:textbox", "Zoom, in percent")
            }
            QQC2.Label {
                text: i18nc("@label percent sign", "%")
            }
            Item {
                Layout.fillWidth: true
            }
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
