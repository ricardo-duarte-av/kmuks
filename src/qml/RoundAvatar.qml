// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components

/**
 * A round picture, or initials while there is none. Kirigami Addons' Avatar rounds pictures with
 * a ShadowedTexture that fills their transparent parts with white; this one keeps them clear.
 */
Item {
    id: root

    property string name
    property url source
    readonly property bool loaded: picture.status === Image.Ready

    implicitWidth: Kirigami.Units.iconSizes.medium
    implicitHeight: implicitWidth

    Components.Avatar {
        anchors.fill: parent
        visible: !root.loaded
        name: root.name
        source: ""
    }

    Image {
        id: picture
        readonly property real diameter: Math.min(root.width, root.height)
        anchors.centerIn: parent
        width: diameter
        height: diameter
        visible: root.loaded
        source: root.source
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        retainWhileLoading: true
        mipmap: true
        sourceSize.width: diameter * Screen.devicePixelRatio
        sourceSize.height: diameter * Screen.devicePixelRatio
        layer.enabled: GraphicsInfo.api !== GraphicsInfo.Software
        layer.textureSize: Qt.size(diameter * Screen.devicePixelRatio, diameter * Screen.devicePixelRatio)
        layer.effect: Kirigami.ShadowedTexture {
            radius: picture.diameter / 2
            color: "transparent"
        }
    }
}
