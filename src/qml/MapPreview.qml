// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami

/**
 * A still map around a point, from slippy-map tiles ({z}/{x}/{y}, like gomuks web's Leaflet
 * maps), with a pin on the point. Only the tiles it covers are fetched.
 */
Item {
    id: map

    required property real latitude
    required property real longitude
    /** The tile URL template, with {z}, {x} and {y} (gomuks' leaflet_tile_template). */
    property string tileTemplate: "https://tile.openstreetmap.org/{z}/{x}/{y}.png"
    property int zoom: 15
    readonly property int tileSize: 256

    clip: true

    // The point in world pixels at this zoom (Web Mercator).
    readonly property real worldSize: tileSize * Math.pow(2, zoom)
    readonly property real pointX: (longitude + 180) / 360 * worldSize
    readonly property real pointY: {
        const lat = Math.max(-85.0511, Math.min(85.0511, latitude)) * Math.PI / 180
        return (1 - Math.log(Math.tan(lat) + 1 / Math.cos(lat)) / Math.PI) / 2 * worldSize
    }
    // The world pixel at the map's top left corner, so the point sits in the middle.
    readonly property real originX: pointX - width / 2
    readonly property real originY: pointY - height / 2
    readonly property int firstTileX: Math.floor(originX / tileSize)
    readonly property int firstTileY: Math.floor(originY / tileSize)
    readonly property int columns: Math.ceil((originX + width) / tileSize) - firstTileX
    readonly property int rows: Math.ceil((originY + height) / tileSize) - firstTileY

    function tileUrl(x, y) {
        const count = Math.pow(2, zoom)
        if (y < 0 || y >= count) {
            return ""
        }
        const wrappedX = ((x % count) + count) % count
        const url = tileTemplate.replace("{z}", zoom).replace("{x}", wrappedX).replace("{y}", y).replace("{s}", "a")
        return "image://maptile/" + encodeURIComponent(url)
    }

    Rectangle {
        anchors.fill: parent
        color: Kirigami.Theme.alternateBackgroundColor
    }

    Repeater {
        model: map.width > 0 && map.height > 0 ? map.columns * map.rows : 0
        delegate: Image {
            required property int index
            readonly property int tileX: map.firstTileX + index % map.columns
            readonly property int tileY: map.firstTileY + Math.floor(index / map.columns)
            x: tileX * map.tileSize - map.originX
            y: tileY * map.tileSize - map.originY
            width: map.tileSize
            height: map.tileSize
            source: map.tileUrl(tileX, tileY)
            asynchronous: true
            cache: true
        }
    }

    // The pin, its tip on the point.
    Kirigami.Icon {
        width: Kirigami.Units.iconSizes.medium
        height: width
        x: (map.width - width) / 2
        y: map.height / 2 - height
        source: "mark-location"
        color: Kirigami.Theme.negativeTextColor
        isMask: true
    }

    // Tiles' data credit (OpenStreetMap's licence asks for it).
    Rectangle {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: credit.implicitWidth + 4
        height: credit.implicitHeight
        color: Qt.rgba(1, 1, 1, 0.7)
        visible: map.tileTemplate.indexOf("openstreetmap") >= 0
        Text {
            id: credit
            anchors.centerIn: parent
            text: "© OpenStreetMap"
            font.pixelSize: 9
            color: "black"
        }
    }
}
