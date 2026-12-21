// SPDX-License-Identifier: GPL-3.0-or-later
import QtCore
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import pt.aguiarvieira.kmuks

/**
 * The main window's content for one account, in columns anchored to the left: spaces, rooms, the
 * open room, and a side panel (room details, a person, a thread; later widgets and calls). The room
 * takes whatever the others leave; every other column can be dragged wider or narrower, and keeps
 * its width.
 */
Kirigami.Page {
    id: view

    required property Account account
    /** The room open in the selected pane. */
    readonly property string currentRoomId: view.activePane < view.paneCount ? (view.paneRooms[view.activePane] || "") : ""
    /** The selected pane's room page, if it has one. */
    property RoomPage roomPage: null
    readonly property bool sidePanelOpen: sideStack.depth > 0

    /** Rooms side by side: the grid asked for in the settings, as far as the room area fits it. */
    readonly property int gridSize: {
        const minWidth = Kirigami.Units.gridUnit * 18
        const minHeight = Kirigami.Units.gridUnit * 14
        let size = AppSettings.roomGrid
        while (size > 1 && (roomArea.width / size < minWidth || roomArea.height / size < minHeight)) {
            --size
        }
        return size
    }
    readonly property int paneCount: gridSize * gridSize
    /** The room in each pane, all 16 kept: panes a smaller window hides come back as they were. */
    property var paneRooms: []
    /** The pane a room picked from the list opens in. */
    property int activePane: 0
    onPaneCountChanged: {
        if (view.activePane >= view.paneCount) {
            view.selectPane(0)
        }
    }

    globalToolBarStyle: Kirigami.ApplicationHeaderStyle.None
    padding: 0

    Settings {
        id: layout
        category: "Layout"
        property bool spacesExpanded: false
        property real spacesWidth: Kirigami.Units.gridUnit * 11
        property real roomListWidth: Kirigami.Units.gridUnit * 20
        property real sidePanelWidth: Kirigami.Units.gridUnit * 22
    }

    /** The pane showing @p roomId, of those on screen, or -1. */
    function paneOf(roomId) {
        for (let i = 0; i < view.paneCount; ++i) {
            if (view.paneRooms[i] === roomId) {
                return i
            }
        }
        return -1
    }

    function setPaneRoom(index, roomId) {
        const rooms = view.paneRooms.slice()
        while (rooms.length <= index) {
            rooms.push("")
        }
        rooms[index] = roomId
        view.paneRooms = rooms
        view.updateRoomPage()
    }

    function selectPane(index) {
        if (index === view.activePane) {
            return
        }
        view.activePane = index
        view.updateRoomPage()
    }

    function updateRoomPage() {
        const pane = panes.itemAt(view.activePane)
        view.roomPage = pane ? pane.page : null
    }

    /**
     * Opens @p roomId in the selected pane (or selects the pane already showing it); the side
     * panel closes, unless @p keepSidePanel (search results).
     */
    function openRoom(roomId, keepSidePanel) {
        const shown = view.paneOf(roomId)
        if (shown >= 0) {
            view.selectPane(shown)
            return
        }
        if (!keepSidePanel) {
            view.closeSidePanel()
        }
        view.setPaneRoom(view.activePane, roomId)
    }

    /** Closes @p roomId's pane, or the selected one's room. */
    function closeRoom(roomId) {
        const index = roomId ? view.paneOf(roomId) : view.activePane
        if (index < 0) {
            return
        }
        if (index === view.activePane) {
            view.closeSidePanel()
        }
        view.setPaneRoom(index, "")
    }

    /** Opens a room, or the invitation dialog for an invited room. */
    /** Opens @p roomId (or offers to join it); shows @p eventId there if given. */
    function showRoom(roomId, eventId) {
        roomList.showRoom(roomId)
        if (eventId && view.roomPage && view.currentRoomId === roomId) {
            view.roomPage.showEvent(eventId)
        }
    }

    /** Someone's page in the side panel: with what they are in the open room, if one is. */
    function openUser(userId) {
        if (view.roomPage) {
            view.roomPage.openUser(userId, userId, "")
        } else {
            view.openSidePanel(Qt.resolvedUrl("UserPage.qml"), { account: view.account, userId: userId, displayName: userId })
        }
    }

    /** Searching messages (in @p roomId, if given) in the side panel. */
    function openSearch(roomId) {
        view.openSidePanel(Qt.resolvedUrl("MessageSearchPage.qml"), { account: view.account, mode: EventListModel.Search, roomId: roomId || "" })
    }

    /** Past mentions and notifications in the side panel. */
    function openMentions(roomId) {
        view.openSidePanel(Qt.resolvedUrl("MessageSearchPage.qml"), { account: view.account, mode: EventListModel.Mentions, roomId: roomId || "" })
    }

    /** Shows @p component alone in the side panel, replacing what was there. */
    function openSidePanel(component, properties) {
        sideStack.clear(QQC2.StackView.Immediate)
        return sideStack.push(component, properties, QQC2.StackView.Immediate)
    }

    /** Shows @p component in the side panel on top of what's there, with a way back. */
    function pushSidePanel(component, properties) {
        return sideStack.push(component, properties)
    }

    function closeSidePanel() {
        sideStack.clear(QQC2.StackView.Immediate)
    }

    QQC2.SplitView {
        id: split
        anchors.fill: parent
        orientation: Qt.Horizontal

        // A one-pixel line, but grabbed anywhere within a few pixels of it.
        // A 5 px bar with a line in the middle; grabbed a little beyond it.
        handle: Item {
            id: splitHandle
            implicitWidth: 5
            Rectangle {
                anchors.fill: parent
                color: Kirigami.Theme.backgroundColor
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: splitHandle.QQC2.SplitHandle.pressed || splitHandle.QQC2.SplitHandle.hovered ? parent.width : 1
                height: parent.height
                color: splitHandle.QQC2.SplitHandle.pressed || splitHandle.QQC2.SplitHandle.hovered ? Kirigami.Theme.highlightColor
                     : Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, Kirigami.Theme.frameContrast)
            }
            containmentMask: Item {
                x: (splitHandle.width - width) / 2
                width: Kirigami.Units.largeSpacing * 2
                height: splitHandle.height
            }
        }

        // Widths are remembered once a drag ends.
        onResizingChanged: {
            if (resizing) {
                return
            }
            if (layout.spacesExpanded) {
                layout.spacesWidth = spaces.width
            }
            layout.roomListWidth = roomList.width
            if (sidePanel.visible) {
                layout.sidePanelWidth = sidePanel.width
            }
        }

        SpacesBar {
            id: spaces
            account: view.account
            proxy: roomList.proxy
            expanded: layout.spacesExpanded
            onToggleExpanded: {
                layout.spacesExpanded = !layout.spacesExpanded
                // A drag replaces the binding with a plain value: set it again.
                QQC2.SplitView.preferredWidth = layout.spacesExpanded ? layout.spacesWidth : collapsedWidth
            }
            onAccountMenuRequested: source => roomList.openAccountMenu(source)
            onManageSpaceRequested: spaceId => view.openSidePanel(Qt.resolvedUrl("SpaceRoomsPage.qml"), { account: view.account, spaceId: spaceId })
            onSpaceSettingsRequested: spaceId => view.openSidePanel(Qt.resolvedUrl("RoomSettingsPage.qml"), { account: view.account, roomId: spaceId })
            // Collapsed it's a fixed strip of icons; expanded it can be dragged.
            readonly property real collapsedWidth: Kirigami.Units.gridUnit * 3
            QQC2.SplitView.minimumWidth: layout.spacesExpanded ? Kirigami.Units.gridUnit * 7 : collapsedWidth
            QQC2.SplitView.maximumWidth: layout.spacesExpanded ? Kirigami.Units.gridUnit * 20 : collapsedWidth
            QQC2.SplitView.preferredWidth: layout.spacesExpanded ? layout.spacesWidth : collapsedWidth
        }

        RoomListPage {
            id: roomList
            account: view.account
            mainView: view
            QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 12
            QQC2.SplitView.maximumWidth: Kirigami.Units.gridUnit * 40
            QQC2.SplitView.preferredWidth: layout.roomListWidth
        }

        Item {
            id: roomArea
            QQC2.SplitView.fillWidth: true
            QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 16

            // Shows through between the panes as a thin line.
            Rectangle {
                anchors.fill: parent
                visible: view.paneCount > 1
                color: Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, Kirigami.Theme.frameContrast)
            }
            GridLayout {
                anchors.fill: parent
                columns: view.gridSize
                rowSpacing: 1
                columnSpacing: 1

                Repeater {
                    id: panes
                    model: 16

                    // One room, or an empty pane waiting for one.
                    delegate: Item {
                        id: pane

                        required property int index
                        readonly property string roomId: view.paneRooms[index] || ""
                        readonly property RoomPage page: loader.item as RoomPage
                        readonly property bool selected: index === view.activePane

                        visible: index < view.paneCount
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        // Equal shares, whatever the content would like.
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 1

                        function load() {
                            if (pane.visible && pane.roomId.length > 0) {
                                loader.setSource(Qt.resolvedUrl("RoomPage.qml"), { account: view.account, roomId: pane.roomId })
                            } else {
                                loader.source = ""
                            }
                        }
                        onRoomIdChanged: load()
                        onVisibleChanged: load()
                        Component.onCompleted: load()

                        Rectangle {
                            anchors.fill: parent
                            color: Kirigami.Theme.backgroundColor
                        }
                        Loader {
                            id: loader
                            anchors.fill: parent
                            onItemChanged: {
                                if (pane.selected) {
                                    view.updateRoomPage()
                                    // Straight to typing, once loading has settled who has the focus.
                                    const page = loader.item as RoomPage
                                    if (page) {
                                        Qt.callLater(() => page.focusComposer())
                                    }
                                }
                            }
                            Binding {
                                target: loader.item
                                property: "selected"
                                value: pane.selected || view.paneCount === 1
                                when: loader.item !== null
                            }
                            Binding {
                                target: loader.item
                                property: "closable"
                                value: view.paneCount > 1
                                when: loader.item !== null
                            }
                            Connections {
                                target: loader.item
                                function onCloseRequested() {
                                    view.closeRoom(pane.roomId)
                                }
                            }
                            // Typing into a pane (Tab, a click into its composer) selects it.
                            onActiveFocusChanged: if (activeFocus) view.selectPane(pane.index)
                        }

                        Kirigami.PlaceholderMessage {
                            anchors.centerIn: parent
                            width: parent.width - Kirigami.Units.gridUnit * 2
                            visible: !loader.item
                            icon.name: "dialog-messages"
                            text: i18nc("@info:placeholder", "No room open")
                            explanation: view.paneCount > 1 ? i18nc("@info:placeholder", "Select this pane, then pick a room from the list.")
                                                            : i18nc("@info:placeholder", "Pick a room from the list.")
                        }

                        // A click anywhere in the pane selects it; the click still goes through.
                        Item {
                            anchors.fill: parent
                            z: 10
                            // Only watches: the press still reaches the buttons and lists below.
                            PointHandler {
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                onActiveChanged: if (active) view.selectPane(pane.index)
                            }
                        }
                        // The selected pane, outlined when there are several.
                        Rectangle {
                            anchors.fill: parent
                            z: 11
                            visible: view.paneCount > 1 && pane.selected
                            color: "transparent"
                            border.width: 2
                            border.color: Kirigami.Theme.highlightColor
                        }
                    }
                }
            }
        }

        // Room details, a person, a thread: one at a time, pages pushed on top of each other.
        QQC2.Control {
            id: sidePanel
            visible: sideStack.depth > 0
            padding: 0
            QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 14
            QQC2.SplitView.maximumWidth: Kirigami.Units.gridUnit * 45
            QQC2.SplitView.preferredWidth: layout.sidePanelWidth
            contentItem: QQC2.StackView {
                id: sideStack
                clip: true
            }
        }
    }
}
