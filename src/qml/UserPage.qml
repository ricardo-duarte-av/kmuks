// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import org.kde.kirigamiaddons.formcard as FormCard
import pt.aguiarvieira.kmuks

/**
 * A person, in the side panel: their profile, a direct chat, mentions, ignoring, moderation in the
 * room it was opened from, the rooms you share and their devices.
 */
Kirigami.ScrollablePage {
    id: page

    required property Account account
    required property string userId
    property string displayName: ""
    property url avatar: ""
    /** The room this was opened from, if any: mentions and moderation apply to it. */
    property string roomId: ""
    /** The room's members, for power levels; null outside a room. */
    property MemberListModel members: null

    signal mentionRequested(string userId, string displayName)

    readonly property bool isSelf: userId === account.userId
    /** Their global profile: every field (MSC4133), as gomuks gives it. */
    property var profile: ({})
    /** Their biography, as HTML gomuks made safe. */
    property string bioHtml: ""
    property bool profileLoaded: false
    /** Their name and picture in this room, if the room gave them other ones. */
    readonly property string roomName: info && info.roomDisplayName ? info.roomDisplayName : ""
    readonly property string roomAvatarMxc: info && info.roomAvatarMxc ? info.roomAvatarMxc : ""
    readonly property string globalName: typeof profile.displayname === "string" ? profile.displayname : ""
    readonly property string globalAvatarMxc: typeof profile.avatar_url === "string" ? profile.avatar_url : ""
    /** The picture shown: theirs in this room, else their global one. */
    readonly property string mainAvatarMxc: roomAvatarMxc || globalAvatarMxc
    readonly property string shownName: roomName || globalName || displayName || userId
    readonly property bool showGlobalName: profileLoaded && roomName.length > 0 && globalName.length > 0 && roomName !== globalName
    readonly property bool showGlobalAvatar: roomAvatarMxc.length > 0 && globalAvatarMxc.length > 0 && roomAvatarMxc !== globalAvatarMxc
    property string avatarFetch: ""
    property url avatarFile: ""
    // The whole file of the shown picture, to play an animated one.
    onMainAvatarMxcChanged: {
        avatarFile = ""
        avatarFetch = mainAvatarMxc.startsWith("mxc://") ? account.transfers.fetch(mainAvatarMxc, false, "avatar") : ""
    }
    readonly property var status: profile["m.status"] && typeof profile["m.status"] === "object" ? profile["m.status"] : null
    readonly property string bannerMxc: typeof profile["chat.commet.profile_banner"] === "string" ? profile["chat.commet.profile_banner"] : ""
    /** Fields shown in their own way; the rest are listed as they are. */
    readonly property var knownFields: ["displayname", "avatar_url", "io.fsky.nyx.pronouns", "m.pronouns", "com.girlkisserwx.pronouns",
        "m.tz", "us.cloke.msc4175.tz", "gay.fomx.biography", "m.status", "chat.commet.profile_banner"]
    readonly property var otherFields: Object.keys(profile).filter(key => knownFields.indexOf(key) < 0).sort()
        .map(key => ({ key: key, value: fieldText(profile[key]) }))

    function fieldText(value) {
        if (value === null || value === undefined) {
            return "null"
        }
        return typeof value === "string" ? value : JSON.stringify(value)
    }

    Connections {
        target: page.avatarFetch.length > 0 ? page.account.transfers : null
        function onFetched(transferId, file, error) {
            if (transferId === page.avatarFetch && file.toString().length > 0) {
                page.avatarFile = file
            }
        }
    }
    property var info: members ? members.memberInfo(userId) : ({})
    property bool ignored: account.isIgnored(userId)
    property var mutualRooms: []
    property string mutualRoomsError: ""
    property var encryption: null
    property string busyWith: ""

    title: shownName
    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    header: PaneHeader {
        page: page
    }
    leftPadding: 0
    rightPadding: 0

    actions: [
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            displayHint: Kirigami.DisplayHint.IconOnly
            onTriggered: applicationWindow().mainView.closeSidePanel()
        }
    ]

    function refreshInfo() {
        page.info = page.members ? page.members.memberInfo(page.userId) : {}
    }

    function load() {
        page.account.exec("get_profile", { user_id: page.userId }, false, (error, data) => {
            if (error.length === 0 && data) {
                // {profile: {...all their profile fields}, bio: {html}}
                const profile = data.profile || {}
                page.profile = profile
                page.bioHtml = data.bio && data.bio.html ? data.bio.html : ""
                page.profileLoaded = true
            }
        })
        if (!page.isSelf) {
            page.account.exec("get_mutual_rooms", { user_id: page.userId }, false, (error, data) => {
                if (error.length > 0) {
                    page.mutualRoomsError = error
                } else {
                    page.mutualRooms = (data && data.joined) ? data.joined : []
                }
            })
        }
        loadDevices()
    }

    function loadDevices() {
        page.account.exec("get_profile_encryption_info", { user_id: page.userId }, false, (error, data) => {
            page.encryption = error.length > 0 ? { error: error } : data
        })
    }

    Component.onCompleted: {
        if (page.roomId.length > 0) {
            page.account.requestMember(page.roomId, page.userId)
        }
        load()
    }

    Connections {
        target: page.account
        function onAccountDataChanged(types) {
            if (types.indexOf("m.ignored_user_list") >= 0) {
                page.ignored = page.account.isIgnored(page.userId)
            }
        }
    }
    Connections {
        target: page.members
        function onCountsChanged() {
            page.refreshInfo()
        }
    }

    /** Pronouns (MSC4247) and time zone (MSC4175), if their profile has them. */
    readonly property string pronouns: {
        let list = profile["io.fsky.nyx.pronouns"] || profile["m.pronouns"] || profile["com.girlkisserwx.pronouns"]
        if (list && !Array.isArray(list) && typeof list === "object") {
            list = [list]
        }
        return Array.isArray(list) ? list.map(p => p && p.summary).filter(s => !!s).join(", ") : ""
    }
    readonly property string timeZone: profile["m.tz"] || profile["us.cloke.msc4175.tz"] || ""

    TextEdit {
        id: clipboard
        visible: false
        // Not "copy": that would hide TextEdit's own copy(), called below.
        function copyToClipboard(text, message) {
            clipboard.text = text
            clipboard.selectAll()
            clipboard.copy()
            applicationWindow().showPassiveNotification(message)
        }
    }

    RoomSettings {
        id: roomSettings
        account: page.account
        roomId: page.roomId
    }

    function setRole(level) {
        page.busyWith = "role"
        roomSettings.setUserPowerLevel(page.userId, level, error => {
            page.busyWith = ""
            if (error) {
                applicationWindow().showPassiveNotification(i18nc("@info", "Could not change the role: %1", error))
            }
        })
    }

    function setMembership(action, reason) {
        page.busyWith = action
        page.account.exec("set_membership", { action: action, room_id: page.roomId, user_id: page.userId, reason: reason }, true, error => {
            page.busyWith = ""
            if (error.length > 0) {
                applicationWindow().showPassiveNotification(i18nc("@info", "Could not do that: %1", error))
            }
            page.refreshInfo()
        })
    }

    ColumnLayout {
        spacing: 0

        // Who they are.
        ColumnLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            // Their banner (chat.commet.profile_banner), behind the picture.
            Image {
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 6
                Layout.bottomMargin: -Kirigami.Units.gridUnit * 4
                visible: page.bannerMxc.length > 0 && status !== Image.Error
                source: visible ? page.account.mediaImageUrl(page.bannerMxc, false) : ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                clip: true
            }
            // Their picture, as large as the panel allows; with a room-specific one, their global
            // one in the corner.
            Item {
                id: avatarBox
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredWidth: Math.max(Kirigami.Units.gridUnit * 4, Math.min(page.width - Kirigami.Units.largeSpacing * 4, Kirigami.Units.gridUnit * 16))
                Layout.preferredHeight: Layout.preferredWidth
                RoundAvatar {
                    anchors.fill: parent
                    name: page.shownName
                    source: page.mainAvatarMxc.length > 0 ? page.account.mediaImageUrl(page.mainAvatarMxc) : page.avatar
                    visible: animatedAvatar.status !== AnimatedImage.Ready
                }
                // The whole picture, moving if it's animated, in the same circle.
                AnimatedImage {
                    id: animatedAvatar
                    anchors.fill: parent
                    source: page.avatarFile
                    fillMode: Image.PreserveAspectCrop
                    visible: false
                    playing: status === AnimatedImage.Ready
                }
                Kirigami.ShadowedTexture {
                    anchors.fill: parent
                    visible: animatedAvatar.status === AnimatedImage.Ready
                    radius: width / 2
                    // Keeps the picture's transparency (it fills with white otherwise).
                    color: "transparent"
                    source: animatedAvatar
                }
                Rectangle {
                    visible: page.showGlobalAvatar
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    width: parent.width * 0.32
                    height: width
                    radius: width / 2
                    color: Kirigami.Theme.backgroundColor
                    RoundAvatar {
                        anchors.fill: parent
                        anchors.margins: 3
                        name: page.globalName || page.userId
                        source: page.globalAvatarMxc.length > 0 ? page.account.mediaImageUrl(page.globalAvatarMxc) : ""
                    }
                    QQC2.ToolTip.text: i18nc("@info:tooltip", "Their global picture")
                    QQC2.ToolTip.visible: badgeHover.hovered
                    HoverHandler {
                        id: badgeHover
                    }
                }
            }
            Kirigami.Heading {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: page.shownName
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                visible: page.showGlobalName
                text: i18nc("@info their name outside this room", "Global display name: %1", page.globalName)
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                opacity: 0.8
            }
            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: page.userId
                textFormat: Text.PlainText
                wrapMode: Text.WrapAnywhere
                opacity: 0.7
            }
            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                visible: text.length > 0
                text: [page.pronouns, page.timeZone.length > 0 ? i18nc("@info their local time", "Local time %1", localTime.text) : ""]
                      .filter(s => s.length > 0).join(" · ")
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                opacity: 0.8
                QQC2.Label {
                    id: localTime
                    visible: false
                    function update() {
                        if (page.timeZone.length === 0) {
                            return
                        }
                        try {
                            text = new Date().toLocaleTimeString(Qt.locale().name.replace("_", "-"), { timeZone: page.timeZone, hour: "2-digit", minute: "2-digit" })
                        } catch (e) {
                            text = page.timeZone
                        }
                    }
                    Component.onCompleted: update()
                    Timer {
                        interval: 30000
                        running: page.timeZone.length > 0
                        repeat: true
                        triggeredOnStart: true
                        onTriggered: localTime.update()
                    }
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                visible: page.members !== null && (page.info.powerLevel || 0) > 0
                text: (page.info.powerLevel || 0) > 100 ? i18nc("@info", "Owner of this room")
                    : (page.info.powerLevel || 0) >= 100 ? i18nc("@info", "Admin of this room")
                    : (page.info.powerLevel || 0) >= 50 ? i18nc("@info", "Moderator of this room")
                    : i18nc("@info", "Power level %1 in this room", page.info.powerLevel)
                font: Kirigami.Theme.smallFont
                opacity: 0.7
            }
            // Their status (m.status): an emoji and a few words.
            QQC2.Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                visible: text.length > 0
                text: page.status ? [page.status.emoji || "", page.status.text || ""].filter(s => s.length > 0).join(" ") : ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                font.italic: true
            }
            // Their biography.
            TextEdit {
                id: bio
                Layout.fillWidth: true
                Layout.topMargin: Kirigami.Units.smallSpacing
                visible: page.bioHtml.length > 0
                // gomuks points its pictures at its own media URLs: load them from here. Custom
                // emoji at the size such bios are drawn for.
                text: page.account.inlineImages(page.bioHtml, true, Kirigami.Units.gridUnit * 2)
                textFormat: TextEdit.RichText
                wrapMode: TextEdit.Wrap
                readOnly: true
                selectByMouse: true
                color: Kirigami.Theme.textColor
                selectedTextColor: Kirigami.Theme.highlightedTextColor
                selectionColor: Kirigami.Theme.highlightColor
                onLinkActivated: link => applicationWindow().openLink(link)
                HoverHandler {
                    cursorShape: bio.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.IBeamCursor
                }
            }
            // Every other profile field, as it is.
            Kirigami.LinkButton {
                id: moreFields
                property bool expanded: false
                Layout.alignment: Qt.AlignHCenter
                visible: page.otherFields.length > 0
                text: expanded ? i18nc("@action:button", "Hide other profile fields")
                               : i18ncp("@action:button", "Show %1 other profile field", "Show %1 other profile fields", page.otherFields.length)
                onClicked: expanded = !expanded
            }
            Repeater {
                model: moreFields.expanded ? page.otherFields : []
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: modelData.key
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        font: Kirigami.Theme.smallFont
                        opacity: 0.7
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        text: modelData.value
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        font.family: "monospace"
                        font.pointSize: Kirigami.Theme.smallFont.pointSize
                        maximumLineCount: 6
                        elide: Text.ElideRight
                    }
                }
            }
        }

        FormCard.FormCard {
            FormCard.FormButtonDelegate {
                readonly property string dm: page.account.directChatWith(page.userId)
                visible: !page.isSelf
                icon.name: "im-user"
                text: dm.length > 0 ? i18nc("@action:button", "Open Direct Chat") : i18nc("@action:button", "Start Direct Chat")
                enabled: page.busyWith.length === 0
                onClicked: {
                    page.busyWith = "dm"
                    page.account.startDirectChat(page.userId, (roomId, error) => {
                        page.busyWith = ""
                        if (error.length > 0) {
                            applicationWindow().showPassiveNotification(i18nc("@info", "Could not start the chat: %1", error))
                            return
                        }
                        AccountManager.requestRoom(page.account, roomId)
                    })
                }
            }
            FormCard.FormButtonDelegate {
                visible: page.roomId.length > 0
                icon.name: "mail-reply-all"
                text: i18nc("@action:button", "Mention")
                onClicked: page.mentionRequested(page.userId, page.shownName)
            }
            FormCard.FormButtonDelegate {
                icon.name: "edit-copy"
                text: i18nc("@action:button", "Copy User ID")
                onClicked: clipboard.copyToClipboard(page.userId, i18nc("@info", "User ID copied"))
            }
            FormCard.FormButtonDelegate {
                icon.name: "link"
                text: i18nc("@action:button", "Copy Link")
                onClicked: clipboard.copyToClipboard(page.account.permalink(page.userId), i18nc("@info", "Link copied"))
            }
            FormCard.FormSwitchDelegate {
                visible: !page.isSelf
                icon.name: "im-ban-user"
                text: i18nc("@option:check", "Ignore")
                description: i18nc("@info", "Hide their messages and invitations everywhere.")
                checked: page.ignored
                onToggled: page.account.setIgnored(page.userId, checked, error => {
                    if (error.length > 0) {
                        applicationWindow().showPassiveNotification(i18nc("@info", "Could not change that: %1", error))
                    }
                    page.ignored = page.account.isIgnored(page.userId)
                })
            }
        }

        FormCard.FormHeader {
            visible: moderation.visible
            title: i18nc("@title:group", "In this room")
        }
        FormCard.FormCard {
            id: moderation
            visible: page.info.canInvite || page.info.canKick || page.info.canBan || page.info.canUnban || page.info.canChangeRole || false
            FormCard.FormComboBoxDelegate {
                id: role
                visible: page.info.canChangeRole || false
                readonly property int level: page.info.powerLevel || 0
                readonly property var levels: {
                    const all = [
                        { value: 0, text: i18nc("@item:inlistbox", "Member") },
                        { value: 50, text: i18nc("@item:inlistbox", "Moderator") },
                        { value: 100, text: i18nc("@item:inlistbox", "Administrator") },
                    ].filter(l => l.value <= (page.info.maxRoleLevel || 0) || l.value === level)
                    if (!all.some(l => l.value === level)) {
                        all.push({ value: level, text: i18nc("@item:inlistbox", "Custom (%1)", level) })
                    }
                    return all
                }
                text: i18nc("@label:listbox", "Role")
                textRole: "text"
                valueRole: "value"
                model: levels
                currentIndex: Math.max(0, indexOfValue(level))
                enabled: page.busyWith.length === 0
                onActivated: {
                    const wanted = currentValue
                    if (wanted === level) {
                        return
                    }
                    if (page.isSelf && wanted < level) {
                        demotePrompt.wanted = wanted
                        demotePrompt.open()
                        currentIndex = Math.max(0, indexOfValue(level))
                        return
                    }
                    page.setRole(wanted)
                }
            }
            FormCard.FormButtonDelegate {
                visible: page.info.canInvite || false
                icon.name: "list-add-user"
                text: i18nc("@action:button", "Invite")
                enabled: page.busyWith.length === 0
                onClicked: page.setMembership("invite", "")
            }
            FormCard.FormButtonDelegate {
                visible: page.info.canKick || false
                icon.name: "im-kick-user"
                text: page.info.membership === "invite" ? i18nc("@action:button", "Withdraw Invitation…") : i18nc("@action:button", "Remove from Room…")
                enabled: page.busyWith.length === 0
                onClicked: reasonDialog.ask("kick")
            }
            FormCard.FormButtonDelegate {
                visible: page.info.canBan || false
                icon.name: "im-ban-user"
                text: i18nc("@action:button", "Ban…")
                enabled: page.busyWith.length === 0
                onClicked: reasonDialog.ask("ban")
            }
            FormCard.FormButtonDelegate {
                visible: page.info.canUnban || false
                icon.name: "edit-undo"
                text: i18nc("@action:button", "Lift Ban")
                enabled: page.busyWith.length === 0
                onClicked: page.setMembership("unban", "")
            }
        }

        Kirigami.PromptDialog {
            id: demotePrompt
            property int wanted: 0
            title: i18nc("@title:dialog", "Lower Your Own Role?")
            subtitle: i18nc("@info", "You won't be able to take it back unless someone else gives it to you again.")
            standardButtons: Kirigami.Dialog.Cancel
            customFooterActions: Kirigami.Action {
                text: i18nc("@action:button", "Lower It")
                onTriggered: {
                    demotePrompt.close()
                    page.setRole(demotePrompt.wanted)
                }
            }
        }

        FormCard.FormHeader {
            visible: !page.isSelf
            title: i18nc("@title:group", "Rooms in common")
        }
        FormCard.FormCard {
            visible: !page.isSelf
            FormCard.FormTextDelegate {
                visible: page.mutualRooms.length === 0
                text: page.mutualRoomsError.length > 0 ? i18nc("@info", "Your server can't tell which rooms you share.")
                                                       : i18nc("@info", "None")
            }
            Repeater {
                model: page.mutualRooms
                delegate: FormCard.FormButtonDelegate {
                    required property string modelData
                    text: page.account.roomDisplayName(modelData)
                    leading: RoundAvatar {
                        implicitWidth: Kirigami.Units.iconSizes.medium
                        implicitHeight: Kirigami.Units.iconSizes.medium
                        name: page.account.roomDisplayName(modelData)
                        source: page.account.roomAvatar(modelData)
                    }
                    onClicked: AccountManager.requestRoom(page.account, modelData)
                }
            }
        }

        FormCard.FormHeader {
            title: i18nc("@title:group", "Sessions")
        }
        FormCard.FormCard {
            FormCard.FormTextDelegate {
                visible: page.encryption === null
                text: i18nc("@info", "Loading…")
            }
            FormCard.FormTextDelegate {
                visible: page.encryption !== null && page.encryption.error !== undefined
                text: page.encryption && page.encryption.error ? page.encryption.error : ""
            }
            FormCard.FormButtonDelegate {
                visible: page.encryption !== null && page.encryption.devices_tracked === false
                icon.name: "view-refresh"
                text: i18nc("@action:button", "Fetch Their Sessions")
                description: i18nc("@info", "gomuks doesn't keep track of this person's sessions yet.")
                onClicked: page.account.exec("track_user_devices", { user_id: page.userId }, true, () => page.loadDevices())
            }
            FormCard.FormTextDelegate {
                visible: page.encryption !== null && page.encryption.devices_tracked === true
                text: page.encryption && page.encryption.user_trusted ? i18nc("@info", "Identity verified") : i18nc("@info", "Identity not verified")
                icon.name: page.encryption && page.encryption.user_trusted ? "security-high" : "security-medium"
            }
            Repeater {
                model: page.encryption && page.encryption.devices ? page.encryption.devices : []
                delegate: FormCard.FormTextDelegate {
                    required property var modelData
                    text: modelData.name || modelData.device_id
                    description: modelData.device_id + " · " + ({
                        "verified": i18nc("@info device trust", "Verified"),
                        "cross-signed-verified": i18nc("@info device trust", "Verified"),
                        "cross-signed-tofu": i18nc("@info device trust", "Signed by their identity"),
                        "cross-signed-untrusted": i18nc("@info device trust", "Signed, identity not verified"),
                        "blacklisted": i18nc("@info device trust", "Blocked"),
                    }[modelData.trust_state] || i18nc("@info device trust", "Not verified"))
                    icon.name: (modelData.trust_state || "").indexOf("verified") >= 0 && modelData.trust_state !== "unverified"
                               ? "security-high" : "security-low"
                }
            }
        }

        Item {
            Layout.preferredHeight: Kirigami.Units.largeSpacing
        }
    }

    Kirigami.PromptDialog {
        id: reasonDialog
        property string action
        function ask(action) {
            reasonDialog.action = action
            reasonField.text = ""
            open()
        }
        title: action === "ban" ? i18nc("@title:dialog", "Ban %1", page.shownName)
                                : i18nc("@title:dialog", "Remove %1", page.shownName)
        subtitle: action === "ban" ? i18n("They will be removed and can't come back until the ban is lifted.")
                                   : i18n("They can come back if the room lets them.")
        standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
        onAccepted: page.setMembership(reasonDialog.action, reasonField.text.trim())
        QQC2.TextField {
            id: reasonField
            placeholderText: i18nc("@info:placeholder", "Reason (optional)")
            Accessible.name: i18nc("@label", "Reason")
            onAccepted: reasonDialog.accept()
        }
    }
}
