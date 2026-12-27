// SPDX-License-Identifier: GPL-3.0-or-later
pragma Singleton

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

/**
 * The main window's look: rounded panels floating on a tinted backdrop, told apart by shade and
 * space rather than lines. Sizes follow Kirigami.Units; colours are mixed from the Plasma scheme's
 * (passed in: this singleton has no place in the window to take a colour set from).
 */
QtObject {
    /** Between panels, and around them. */
    readonly property real gap: Kirigami.Units.mediumSpacing
    /** Between a panel's edge and the rows in it. */
    readonly property real rowInset: Kirigami.Units.smallSpacing
    /** Rows, bubbles, media. */
    readonly property real rowRadius: Kirigami.Units.cornerRadius + 1
    /** Panels: concentric with the rows in them, so nothing needs clipping at the corners. */
    readonly property real panelRadius: rowRadius + rowInset
    /** Every column's header, so they line up. */
    readonly property real headerHeight: Kirigami.Units.gridUnit * 3 + Kirigami.Units.smallSpacing

    /**
     * The scheme's small font, if it is one. Without KDE's platform theme (the AppImage) Qt makes
     * one up, which can be larger than the normal font and of another family (Noto Sans Arabic, with
     * lines twice as tall): then the normal font, smaller.
     */
    readonly property font smallFont: {
        const small = Kirigami.Theme.smallFont
        const normal = Kirigami.Theme.defaultFont
        return small.family === normal.family && small.pointSize < normal.pointSize ? small
             : Qt.font({ family: normal.family, pointSize: Math.max(6, normal.pointSize * 0.85) })
    }

    /** People's names, by TimelineModel's senderColor; rooms' tints. */
    readonly property var senderColors: ["#e0457b", "#2e86de", "#20bf6b", "#a55eea", "#fa8231",
                                         "#0fb9b1", "#eb3b5a", "#3867d6", "#8854d0", "#f7b731"]

    readonly property Component scrollBar: Component {
        SlimScrollBar {}
    }
    /**
     * Gives @p view (a ScrollView) a slim scroll bar in place of its own. Not declared inside the
     * view: it, and Kirigami's pages, take any item there for their content.
     */
    function slimScrollBar(view) {
        const old = view.T.ScrollBar.vertical
        const bar = scrollBar.createObject(view)
        bar.parent = view
        view.T.ScrollBar.vertical = bar
        bar.x = Qt.binding(() => bar.mirrored ? 0 : view.width - bar.width)
        bar.y = Qt.binding(() => view.topPadding)
        bar.width = Qt.binding(() => bar.implicitWidth)
        bar.height = Qt.binding(() => view.availableHeight)
        if (old) {
            old.parent = null
        }
    }

    /** @p base with @p amount (0 to 1) of @p other in it. */
    function mix(base, other, amount) {
        return Kirigami.ColorUtils.linearInterpolation(base, other, amount)
    }

    /** Room at both ends of a pill, inside it. */
    readonly property int pillPadding: 5
    function hasPills(html) {
        return html.includes("class=\"kmuks-pill\"")
    }
    /** The user or room a pill's link is to: rooms by ID if known, for the same colour as elsewhere. */
    function linkedId(account, link) {
        const target = account.resolveLink(link)
        return target.joinedRoomId || target.identifier || ""
    }
    /**
     * Links to users and rooms (a.kmuks-pill, see Pills.h) in a colour that reads on their pill,
     * with room at both ends for it: it is drawn behind them (TextBackground).
     */
    function markPills(account, html) {
        if (!hasPills(html)) {
            return html
        }
        const spaced = "style=\"letter-spacing: " + pillPadding + "px\""
        return html.replace(/class="kmuks-pill" href="([^"]*)"/g, (match, href) => {
                       const link = href.replace(/&#(\d+);/g, (m, code) => String.fromCodePoint(code)).replace(/&amp;/g, "&")
                       return "style=\"text-decoration: none; color: " + textOn(colorFor(linkedId(account, link))) + "\" href=\"" + href + "\""
                   })
                   .replace(/class="kmuks-pill-(before|end)"/g, spaced)
    }

    /** White or black, whichever reads on @p background (one of senderColors, say). */
    function textOn(background) {
        const linear = c => c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4)
        const color = Qt.color(background)
        const luminance = 0.2126 * linear(color.r) + 0.7152 * linear(color.g) + 0.0722 * linear(color.b)
        // White down to a contrast of 3:1: it looks better on strong colours.
        return luminance < 0.3 ? "#ffffff" : "#000000"
    }

    /** Always the same colour for the same @p id. */
    function colorFor(id) {
        let sum = 0
        for (let i = 0; i < id.length; ++i) {
            sum += id.charCodeAt(i)
        }
        return senderColors[sum % senderColors.length]
    }
}
