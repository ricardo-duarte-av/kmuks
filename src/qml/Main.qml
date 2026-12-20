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

    function showSettings() {
        if (AccountManager.activeAccount) {
            pageStack.layers.push(settingsComponent, { account: AccountManager.activeAccount })
        }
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
        id: aboutComponent
        AboutPage {}
    }

    Connections {
        target: AccountManager
        function onActiveAccountChanged() {
            root.showMainView()
        }
        function onRoomRequested(account, roomId) {
            if (root.mainView && root.mainView.account === account) {
                root.mainView.showRoom(roomId)
            }
        }
    }

    Component.onCompleted: showMainView()

    Shortcut {
        sequences: [StandardKey.Quit]
        context: Qt.ApplicationShortcut
        onActivated: Qt.quit()
    }
}
