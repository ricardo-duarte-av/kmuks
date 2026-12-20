// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

Kirigami.ApplicationWindow {
    id: root

    // Qt appends the application name itself.
    title: AccountManager.activeAccount ? (AccountManager.activeAccount.displayName || AccountManager.activeAccount.username) : ""

    minimumWidth: Kirigami.Units.gridUnit * 20
    minimumHeight: Kirigami.Units.gridUnit * 20
    width: Kirigami.Units.gridUnit * 60
    height: Kirigami.Units.gridUnit * 40

    pageStack.defaultColumnWidth: Kirigami.Units.gridUnit * 20
    pageStack.globalToolBar.style: Kirigami.ApplicationHeaderStyle.ToolBar

    // When a column closes (a side panel), the view would stay scrolled where it was, leaving a gap
    // on the right: bring the columns that remain back into view.
    Connections {
        target: root.pageStack
        property int lastDepth: 0
        function onDepthChanged() {
            const depth = root.pageStack.depth
            if (depth > 0 && depth < lastDepth) {
                // After the column has gone (it animates out).
                closedColumnTimer.restart()
            }
            lastDepth = depth
        }
    }
    Timer {
        id: closedColumnTimer
        interval: Kirigami.Units.longDuration + 50
        onTriggered: {
            const view = root.pageStack.columnView
            view.contentX = Math.max(0, Math.min(view.contentX, view.contentWidth - view.width))
        }
    }

    function showAbout() {
        pageStack.layers.push(aboutComponent)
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
            pageStack.push(roomListComponent, { account: AccountManager.activeAccount })
        } else {
            pageStack.push(loginComponent, { canCancel: false })
        }
    }

    Component {
        id: loginComponent
        LoginPage {}
    }

    Component {
        id: roomListComponent
        RoomListPage {}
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
            const list = root.pageStack.items[0]
            if (list && list.account === account && list.showRoom) {
                list.showRoom(roomId)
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
