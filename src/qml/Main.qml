// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

Kirigami.ApplicationWindow {
    id: root

    // Qt appends the application name itself.
    title: AccountManager.activeAccount ? (AccountManager.activeAccount.displayName || AccountManager.activeAccount.username) : ""

    minimumWidth: Kirigami.Units.gridUnit * 34
    minimumHeight: Kirigami.Units.gridUnit * 20
    width: Kirigami.Units.gridUnit * 60
    height: Kirigami.Units.gridUnit * 40

    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.ToolBar
    pageStack.columnView.columnResizeMode: Kirigami.ColumnView.SingleColumn

    /** The account's columns (rooms, the open room, the side panel), when an account is open. */
    readonly property MainView mainView: pageStack.items.length > 0 ? (pageStack.items[0] as MainView) : null

    function showAbout() {
        pageStack.layers.push(aboutComponent)
    }

    /**
     * Shows the media at @p mxc: pictures here, the rest in its program. What it is isn't known
     * until it's downloaded; programs and unknown files are only offered to be saved.
     */
    function openMedia(account, mxc) {
        openingMedia.restart()
        account.transfers.inspect(mxc, (media, error) => {
            openingMedia.stop()
            if (error) {
                root.showPassiveNotification(i18nc("@info", "Could not open the media: %1", error))
            } else if (media.kind === "image") {
                root.openImage({ account: account, source: media.source, mxc: media.mxc, encrypted: media.encrypted, fileName: media.fileName })
            } else if (media.kind === "file") {
                if (!Qt.openUrlExternally(media.file)) {
                    root.showPassiveNotification(i18nc("@info", "No program could open %1", media.fileName))
                }
            } else {
                root.showPassiveNotification(i18nc("@info", "This link leads to a program or an unknown kind of file"), "long",
                                             i18nc("@action:button", "Save As…"), () => {
                    saveMediaDialog.account = account
                    saveMediaDialog.media = media
                    saveMediaDialog.selectedFile = media.fileName
                    saveMediaDialog.open()
                })
            }
        })
    }
    // Only said if it takes a while.
    Timer {
        id: openingMedia
        interval: 1000
        onTriggered: root.showPassiveNotification(i18nc("@info", "Opening the media…"), "short")
    }
    Dialogs.FileDialog {
        id: saveMediaDialog
        property Account account
        property var media
        fileMode: Dialogs.FileDialog.SaveFile
        onAccepted: account.transfers.save(media.mxc, media.encrypted, selectedFile)
    }

    /**
     * Follows a link: matrix: URIs, matrix.to links, bare IDs and mxc:// media open here, with the
     * account that is in the room (the active one first); anything else goes to the browser.
     */
    function openLink(link) {
        const active = AccountManager.activeAccount
        const target = active ? active.resolveLink(link) : ({})
        if (!target.kind || !root.mainView) {
            Qt.openUrlExternally(link)
            return
        }
        if (target.kind === "media") {
            root.openMedia(active, target.mxc)
            return
        }
        if (target.kind === "user") {
            const dm = target.action === "chat" ? active.directChatWith(target.identifier) : ""
            if (dm.length > 0) {
                root.mainView.showRoom(dm)
            } else {
                root.mainView.openUser(target.identifier)
            }
            return
        }
        const account = AccountManager.accountInRoom(target.identifier) || active
        const resolved = account === active ? target : account.resolveLink(link)
        if (resolved.joinedRoomId) {
            AccountManager.requestRoom(account, resolved.joinedRoomId, resolved.eventId || "")
        } else {
            joinPrompt.show(resolved)
        }
    }

    /** A room the user isn't in: what the server says about it, and joining. */
    Kirigami.Dialog {
        id: joinPrompt
        property var target: ({})
        property var summary: ({})
        property string error: ""
        property bool busy: false

        property int request: 0

        function show(target) {
            const request = ++joinPrompt.request
            joinPrompt.target = target
            joinPrompt.summary = ({})
            joinPrompt.error = ""
            joinPrompt.busy = true
            joinPrompt.open()
            const account = AccountManager.activeAccount
            account.exec("get_room_summary", { room_id_or_alias: target.identifier, via: target.via || [] }, false, (error, data) => {
                if (request !== joinPrompt.request) {
                    return
                }
                joinPrompt.busy = false
                if (!error && data) {
                    joinPrompt.summary = data
                }
            })
        }

        title: i18nc("@title:dialog", "Join Room?")
        preferredWidth: Kirigami.Units.gridUnit * 24
        padding: Kirigami.Units.largeSpacing
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action {
                text: joinPrompt.summary.room_type === "m.space" ? i18nc("@action:button", "Join Space") : i18nc("@action:button", "Join")
                icon.name: "irc-join-channel"
                onTriggered: {
                    const account = AccountManager.activeAccount
                    const target = joinPrompt.target
                    joinPrompt.error = ""
                    account.joinRoomVia(target.identifier, target.via || [], (roomId, error) => {
                        if (error) {
                            joinPrompt.error = error
                            return
                        }
                        joinPrompt.close()
                        root.mainView.showRoom(roomId, target.eventId || "")
                    })
                }
            },
            Kirigami.Action {
                text: i18nc("@action:button", "Cancel")
                icon.name: "dialog-cancel"
                onTriggered: joinPrompt.close()
            }
        ]

        ColumnLayout {
            spacing: Kirigami.Units.largeSpacing
            RowLayout {
                spacing: Kirigami.Units.largeSpacing
                RoundAvatar {
                    Layout.preferredWidth: Kirigami.Units.iconSizes.large
                    Layout.preferredHeight: Kirigami.Units.iconSizes.large
                    Layout.alignment: Qt.AlignTop
                    name: joinPrompt.summary.name || joinPrompt.target.identifier || ""
                    source: joinPrompt.summary.avatar_url && AccountManager.activeAccount
                            ? AccountManager.activeAccount.mediaImageUrl(joinPrompt.summary.avatar_url) : ""
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0
                    Kirigami.Heading {
                        Layout.fillWidth: true
                        level: 3
                        text: joinPrompt.summary.name || joinPrompt.summary.canonical_alias || joinPrompt.target.identifier || ""
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: joinPrompt.summary.canonical_alias && joinPrompt.summary.name ? joinPrompt.summary.canonical_alias : ""
                        textFormat: Text.PlainText
                        opacity: 0.7
                        elide: Text.ElideRight
                    }
                    QQC2.Label {
                        Layout.fillWidth: true
                        visible: joinPrompt.summary.num_joined_members !== undefined
                        text: i18ncp("@info", "%1 member", "%1 members", joinPrompt.summary.num_joined_members || 0)
                        opacity: 0.7
                    }
                }
            }
            QQC2.Label {
                Layout.fillWidth: true
                visible: text.length > 0
                text: joinPrompt.summary.topic || ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                maximumLineCount: 6
                elide: Text.ElideRight
            }
            QQC2.BusyIndicator {
                Layout.alignment: Qt.AlignHCenter
                visible: joinPrompt.busy
                running: visible
            }
            QQC2.Label {
                Layout.fillWidth: true
                visible: !joinPrompt.busy && !joinPrompt.summary.room_id && joinPrompt.error.length === 0
                text: i18nc("@info", "You are not in this room, and the server could not tell more about it.")
                wrapMode: Text.Wrap
                opacity: 0.7
            }
            Kirigami.InlineMessage {
                Layout.fillWidth: true
                type: Kirigami.MessageType.Error
                visible: joinPrompt.error.length > 0
                text: joinPrompt.error
            }
        }
    }

    /** Sharing to a room, and forwarding messages. */
    ShareDialog {
        id: shareDialog
        onShareTo: (account, roomId, files, text) => {
            if (shareDialog.forwarding) {
                if (shareDialog.forwardAccount.forwardEvent(shareDialog.forwardRoomId, shareDialog.forwardEventId, account, roomId)) {
                    root.showPassiveNotification(i18nc("@info", "Forwarded to %1", account.roomDisplayName(roomId)))
                } else {
                    root.showPassiveNotification(i18nc("@info", "That message can't be forwarded"))
                }
                return
            }
            AccountManager.requestRoom(account, roomId)
            const page = root.mainView ? root.mainView.roomPage : null
            if (page && page.roomId === roomId) {
                page.receiveShare(files, text)
            }
        }
    }

    /** A picture at full size, over the whole window (ImageViewer's properties). */
    function openImage(properties) {
        imageViewerPopup.createObject(root, { viewerProperties: properties }).open()
    }
    Component {
        id: imageViewerPopup
        QQC2.Popup {
            id: popup
            property var viewerProperties
            parent: QQC2.Overlay.overlay
            x: 0
            y: 0
            width: parent ? parent.width : 0
            height: parent ? parent.height : 0
            padding: 0
            modal: true
            focus: true
            closePolicy: QQC2.Popup.CloseOnEscape
            background: null
            onClosed: destroy()
            contentItem: Loader {
                id: viewerLoader
                Component.onCompleted: setSource(Qt.resolvedUrl("ImageViewer.qml"), popup.viewerProperties)
                Connections {
                    target: viewerLoader.item
                    function onCloseRequested() {
                        popup.close()
                    }
                }
            }
        }
    }

    /** Offers to send @p files and/or @p text to a room to pick. */
    function openShare(files, text) {
        shareDialog.forwardEventId = ""
        shareDialog.forwardAccount = null
        shareDialog.files = files || []
        shareDialog.text = text || ""
        shareDialog.account = AccountManager.activeAccount
        shareDialog.open()
    }

    /** Offers to forward @p eventId of @p roomId (in @p account) to a room to pick. */
    function openForward(account, roomId, eventId, preview) {
        shareDialog.files = []
        shareDialog.text = ""
        shareDialog.forwardAccount = account
        shareDialog.forwardRoomId = roomId
        shareDialog.forwardEventId = eventId
        shareDialog.forwardPreview = preview || ""
        shareDialog.account = account
        shareDialog.open()
    }

    function showSettings() {
        if (AccountManager.activeAccount) {
            pageStack.layers.push(settingsComponent, { account: AccountManager.activeAccount })
        }
    }

    function showNotificationRules() {
        if (AccountManager.activeAccount) {
            pageStack.layers.push(Qt.resolvedUrl("NotificationRulesPage.qml"), { account: AccountManager.activeAccount })
        }
    }

    function showIgnoredUsers() {
        if (AccountManager.activeAccount) {
            pageStack.layers.push(Qt.resolvedUrl("IgnoredUsersPage.qml"), { account: AccountManager.activeAccount })
        }
    }

    function showAppSettings() {
        pageStack.layers.push(appSettingsComponent)
    }

    function showLogin() {
        pageStack.layers.push(loginComponent, { canCancel: true })
    }

    /**
     * Each account's main view, made the first time it's shown and kept: switching back is
     * instant, and finds the account as it was left (its sync never stops anyway).
     */
    property var mainViews: ({})
    Item {
        id: viewCache
        visible: false
    }

    function mainViewFor(account) {
        let view = mainViews[account.id]
        if (!view) {
            view = mainViewComponent.createObject(viewCache, { account: account })
            mainViews[account.id] = view
        }
        return view
    }

    // The other accounts' views are made in the background a little after start, a piece at a
    // time between frames: the first switch to them is instant too.
    Instantiator {
        id: accountList
        model: AccountManager
        delegate: QtObject {
            required property var account
        }
    }
    property var incubating: ({})
    Timer {
        id: prepareViews
        interval: 3000
        onTriggered: {
            for (let i = 0; i < accountList.count; ++i) {
                const account = accountList.objectAt(i).account
                if (root.mainViews[account.id] || root.incubating[account.id]) {
                    continue
                }
                const incubator = mainViewComponent.incubateObject(viewCache, { account: account })
                root.incubating[account.id] = incubator
                const done = () => {
                    delete root.incubating[account.id]
                    if (incubator.status !== Component.Ready) {
                        return
                    }
                    // Shown meanwhile (made then directly), or removed: not needed.
                    if (root.mainViews[account.id] || !root.hasAccount(account.id)) {
                        incubator.object.destroy()
                    } else {
                        root.mainViews[account.id] = incubator.object
                    }
                    prepareViews.restart()
                }
                if (incubator.status === Component.Loading) {
                    incubator.onStatusChanged = done
                } else {
                    done()
                }
                return // one at a time; the timer comes back for the next
            }
        }
    }

    function hasAccount(id) {
        for (let i = 0; i < accountList.count; ++i) {
            const entry = accountList.objectAt(i)
            if (entry && entry.account && entry.account.id === id) {
                return true
            }
        }
        return false
    }

    function showMainView() {
        while (pageStack.layers.depth > 1) {
            pageStack.layers.pop()
        }
        pageStack.clear()
        if (AccountManager.activeAccount) {
            pageStack.push(mainViewFor(AccountManager.activeAccount))
            prepareViews.restart()
        } else {
            pageStack.push(loginComponent, { canCancel: false })
        }
    }

    Component {
        id: loginComponent
        LoginPage {}
    }

    Component {
        id: mainViewComponent
        MainView {}
    }

    Component {
        id: settingsComponent
        SettingsPage {}
    }

    Component {
        id: appSettingsComponent
        AppSettingsPage {}
    }

    Component {
        id: aboutComponent
        AboutPage {}
    }

    Connections {
        target: AccountManager
        function onActiveAccountChanged() {
            root.showMainView()
        }
        function onAccountRemoved(account) {
            const view = root.mainViews[account.id]
            if (view) {
                delete root.mainViews[account.id]
                if (root.pageStack.items.indexOf(view) >= 0) {
                    root.pageStack.clear()
                }
                view.destroy()
            }
        }
        function onLinkRequested(link) {
            root.followPendingLink()
        }
        function onShareRequested() {
            root.followPendingLink()
        }
        function onRoomRequested(account, roomId, eventId) {
            if (root.mainView && root.mainView.account === account) {
                root.mainView.showRoom(roomId, eventId)
            }
        }
    }

    /** Follows a link, or offers a share, from the command line once the account has its rooms. */
    function followPendingLink() {
        const account = AccountManager.activeAccount
        if (root.mainView && account && account.initialSyncDone) {
            const link = AccountManager.takePendingLink()
            if (link.length > 0) {
                root.openLink(link)
            }
            const share = AccountManager.takePendingShare()
            if (share.files || share.text) {
                root.openShare(share.files, share.text)
            }
        }
    }

    Connections {
        target: AccountManager.activeAccount
        function onInitialSyncDoneChanged() {
            root.followPendingLink()
        }
    }

    Component.onCompleted: {
        showMainView()
        followPendingLink()
    }

    Shortcut {
        sequences: [StandardKey.Quit]
        context: Qt.ApplicationShortcut
        onActivated: Qt.quit()
    }
}
