// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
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
     * Follows a link: Matrix links (matrix:, matrix.to) open here (the person, the room, or an
     * offer to join it); others in the browser.
     */
    function openLink(link) {
        const account = AccountManager.activeAccount
        const target = account ? account.resolveLink(link) : ({})
        if (!target.kind || !root.mainView) {
            Qt.openUrlExternally(link)
        } else if (target.kind === "user") {
            root.mainView.openUser(target.identifier)
        } else if (target.joinedRoomId) {
            root.mainView.showRoom(target.joinedRoomId)
        } else {
            joinPrompt.target = target
            joinPrompt.open()
        }
    }

    Kirigami.PromptDialog {
        id: joinPrompt
        property var target: ({})
        property string error: ""
        title: i18nc("@title:dialog", "Join Room?")
        subtitle: error.length > 0 ? error : i18nc("@info", "You are not in %1. Join it?", target.identifier || "")
        standardButtons: Kirigami.Dialog.NoButton
        customFooterActions: [
            Kirigami.Action {
                text: i18nc("@action:button", "Join")
                icon.name: "irc-join-channel"
                onTriggered: {
                    const account = AccountManager.activeAccount
                    joinPrompt.error = ""
                    account.joinRoomVia(joinPrompt.target.identifier, joinPrompt.target.via || [], (roomId, error) => {
                        if (error) {
                            joinPrompt.error = error
                            return
                        }
                        joinPrompt.close()
                        root.mainView.showRoom(roomId)
                    })
                }
            },
            Kirigami.Action {
                text: i18nc("@action:button", "Cancel")
                icon.name: "dialog-cancel"
                onTriggered: joinPrompt.close()
            }
        ]
        onClosed: error = ""
    }

    function showSettings() {
        if (AccountManager.activeAccount) {
            pageStack.layers.push(settingsComponent, { account: AccountManager.activeAccount })
        }
    }

    function showAppSettings() {
        pageStack.layers.push(appSettingsComponent)
    }

    function showLogin() {
        pageStack.layers.push(loginComponent, { canCancel: true })
    }

    function showMainView() {
        while (pageStack.layers.depth > 1) {
            pageStack.layers.pop()
        }
        pageStack.clear()
        if (AccountManager.activeAccount) {
            pageStack.push(mainViewComponent, { account: AccountManager.activeAccount })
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
        function onLinkRequested(link) {
            root.followPendingLink()
        }
        function onRoomRequested(account, roomId) {
            if (root.mainView && root.mainView.account === account) {
                root.mainView.showRoom(roomId)
            }
        }
    }

    /** Follows a link from the command line once the account has its rooms. */
    function followPendingLink() {
        const account = AccountManager.activeAccount
        if (root.mainView && account && account.initialSyncDone) {
            const link = AccountManager.takePendingLink()
            if (link.length > 0) {
                root.openLink(link)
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
