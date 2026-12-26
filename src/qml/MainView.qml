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
    /** The selected pane's side panel pages: each pane keeps its own, shown while it is selected. */
    property QQC2.StackView sideStack: null
    readonly property bool sidePanelOpen: view.sideStack !== null && view.sideStack.depth > 0

    /** Rooms side by side: the grid asked for in the settings, as far as the room area fits it. */
    readonly property int gridSize: {
        const minWidth = Kirigami.Units.gridUnit * 18
        const minHeight = Kirigami.Units.gridUnit * 14
        // Room always kept for the side panel, open or not: opening it then neither squeezes the
        // panes nor changes the grid (which could change the selected pane, and the panel shown).
        const width = split.width - spaces.width - roomListPanel.width - layout.sidePanelWidth - Style.gap * 3
        let size = AppSettings.roomGrid
        while (size > 1 && ((width - Style.gap * (size - 1)) / size < minWidth
                            || (roomArea.height - Style.gap * (size - 1)) / size < minHeight)) {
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

    // What the panels float on: a shade off the window's colour, so that they stand out in colour
    // schemes that give windows and views the same one.
    Kirigami.Theme.colorSet: Kirigami.Theme.Window
    Kirigami.Theme.inherit: false
    background: Rectangle {
        color: Style.mix(Kirigami.Theme.backgroundColor, Kirigami.Theme.textColor, 0.04)
    }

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
        // One pane per room: a pane hidden by a smaller window may still hold it.
        for (let i = 0; i < rooms.length; ++i) {
            if (i !== index && roomId && rooms[i] === roomId) {
                rooms[i] = ""
                view.stackAt(i)?.clear(QQC2.StackView.Immediate)
            }
        }
        rooms[index] = roomId
        view.paneRooms = rooms
        view.updateRoomPage()
        view.savePanes()
    }

    function selectPane(index) {
        if (index === view.activePane) {
            return
        }
        view.activePane = index
        view.sideStack = stacks.itemAt(index) as QQC2.StackView
        view.updateRoomPage()
        view.savePanes()
    }

    function updateRoomPage() {
        const pane = panes.itemAt(view.activePane)
        view.roomPage = pane ? pane.page : null
    }

    /**
     * Opens @p roomId in the selected pane (or selects the pane already showing it). The pane's
     * side panel, about the room it showed, closes, unless @p keepSidePanel (search results).
     */
    function openRoom(roomId, keepSidePanel) {
        const shown = view.paneOf(roomId)
        if (shown >= 0) {
            view.selectPane(shown)
            return
        }
        view.openRoomInPane(view.activePane, roomId, keepSidePanel)
    }

    function openRoomInPane(index, roomId, keepSidePanel) {
        if (!keepSidePanel) {
            view.stackAt(index).clear(QQC2.StackView.Immediate)
        }
        view.setPaneRoom(index, roomId)
    }

    /** Closes @p roomId's pane, or the selected one's room, and its side panel. */
    function closeRoom(roomId) {
        const index = roomId ? view.paneOf(roomId) : view.activePane
        if (index < 0) {
            return
        }
        view.stackAt(index).clear(QQC2.StackView.Immediate)
        view.setPaneRoom(index, "")
    }

    /** Opens @p roomId (or offers to join it); shows @p eventId there if given. */
    function showRoom(roomId, eventId) {
        roomList.showRoom(roomId)
        if (eventId && view.roomPage && view.currentRoomId === roomId) {
            view.roomPage.showEvent(eventId)
        }
    }

    /**
     * Goes to @p eventId in @p roomId for a side panel (search results, mentions) without taking
     * the panel away: in the pane already showing the room, else in the panel's own pane.
     * Returns the room's page.
     */
    function showInRoomFor(panelItem, roomId, eventId) {
        let index = view.paneOf(roomId)
        if (index < 0) {
            index = Math.max(0, view.paneOfPanel(panelItem))
            view.openRoomInPane(index, roomId, true)
        }
        const pane = panes.itemAt(index)
        const page = pane ? pane.page : null
        if (page && eventId.length > 0) {
            page.jumpToEvent(eventId)
        }
        return page
    }

    /** Someone's page in the side panel: with what they are in the open room, if one is. */
    function openUser(userId) {
        if (view.roomPage) {
            view.roomPage.openUser(userId, userId, "")
        } else {
            view.openSidePanel(Qt.resolvedUrl("UserPage.qml"), { account: view.account, userId: userId, displayName: userId })
        }
    }

    /**
     * Searching messages in the side panel: only @p roomId's (in its pane's panel) with
     * @p roomOnly, else everywhere, with a way to limit it to @p roomId, if given.
     */
    function openSearch(roomId, roomOnly) {
        view.openSidePanelFor(roomId || "", Qt.resolvedUrl("MessageSearchPage.qml"), { account: view.account, mode: EventListModel.Search, roomId: roomId || "", roomOnly: roomOnly === true })
    }

    /** Past mentions and notifications in the side panel: as openSearch(). */
    function openMentions(roomId, roomOnly) {
        view.openSidePanelFor(roomId || "", Qt.resolvedUrl("MessageSearchPage.qml"), { account: view.account, mode: EventListModel.Mentions, roomId: roomId || "", roomOnly: roomOnly === true })
    }

    function stackAt(index) {
        return stacks.itemAt(index) as QQC2.StackView
    }

    /** Each account's panes (their rooms, the selected one), as they were left. */
    Settings {
        id: panesStore
        category: "Panes"
    }
    function savePanes() {
        if (view.restoring) {
            return
        }
        panesStore.setValue(view.account.id, JSON.stringify({ rooms: view.paneRooms, active: view.activePane }))
    }
    property bool restoring: false
    function restorePanes() {
        let saved = null
        try {
            saved = JSON.parse(panesStore.value(view.account.id, "null"))
        } catch (e) {
            return
        }
        if (!saved || !Array.isArray(saved.rooms)) {
            return
        }
        view.restoring = true
        // Each room once (earlier versions could leave one in two panes).
        view.paneRooms = saved.rooms.map((roomId, i, all) => typeof roomId === "string" && all.indexOf(roomId) === i ? roomId : "")
        view.selectPane(Math.min(Math.max(0, saved.active | 0), 15))
        view.updateRoomPage()
        view.restoring = false
        view.dropLeftRooms()
    }
    /** Panes showing a room the account is no longer in (left elsewhere meanwhile) are emptied. */
    function dropLeftRooms() {
        if (!view.account.initialSyncDone) {
            return
        }
        for (let i = 0; i < view.paneRooms.length; ++i) {
            if (view.paneRooms[i] && !view.account.isJoined(view.paneRooms[i])) {
                view.stackAt(i).clear(QQC2.StackView.Immediate)
                view.setPaneRoom(i, "")
            }
        }
    }
    Connections {
        target: view.account
        function onInitialSyncDoneChanged() {
            view.dropLeftRooms()
        }
    }

    /** The pane whose side panel holds @p item, or -1. */
    function paneOfPanel(item) {
        const stack = item ? item.QQC2.StackView.view : null
        for (let i = 0; i < stacks.count; ++i) {
            if (stacks.itemAt(i) === stack) {
                return i
            }
        }
        return -1
    }

    /** Shows @p component alone in the selected pane's side panel, replacing what was there. */
    function openSidePanel(component, properties) {
        return view.openSidePanelIn(view.activePane, component, properties)
    }

    /**
     * Shows @p component alone in the side panel of the pane showing @p roomId (selecting it, so
     * the panel is the one on screen), or of the selected pane if none does.
     */
    function openSidePanelFor(roomId, component, properties) {
        const index = roomId.length > 0 ? view.paneOf(roomId) : -1
        if (index >= 0) {
            view.selectPane(index)
        }
        return view.openSidePanel(component, properties)
    }

    function openSidePanelIn(index, component, properties) {
        const stack = view.stackAt(index)
        stack.clear(QQC2.StackView.Immediate)
        return stack.push(component, properties, QQC2.StackView.Immediate)
    }

    /** Shows @p component in the side panel on top of what's there, with a way back. */
    function pushSidePanel(component, properties) {
        return view.sideStack.push(component, properties)
    }

    /** Closes the side panel on screen (the selected pane's). */
    function closeSidePanel() {
        if (view.sideStack) {
            view.sideStack.clear(QQC2.StackView.Immediate)
        }
    }

    QQC2.SplitView {
        id: split
        anchors.fill: parent
        anchors.margins: Style.gap
        anchors.leftMargin: 0
        orientation: Qt.Horizontal

        // The gap between two panels, with a grip while the mouse is on it; grabbed a little beyond it.
        handle: Item {
            id: splitHandle
            implicitWidth: Style.gap
            Rectangle {
                anchors.centerIn: parent
                width: Math.max(2, Style.gap - 2)
                height: Math.min(parent.height, Kirigami.Units.gridUnit * 3)
                radius: width / 2
                color: splitHandle.QQC2.SplitHandle.pressed ? Kirigami.Theme.highlightColor : Qt.alpha(Kirigami.Theme.textColor, 0.35)
                opacity: splitHandle.QQC2.SplitHandle.pressed || splitHandle.QQC2.SplitHandle.hovered ? 1 : 0
                Behavior on opacity {
                    NumberAnimation {
                        duration: Kirigami.Units.shortDuration
                    }
                }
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
            layout.roomListWidth = roomListPanel.width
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

        Panel {
            id: roomListPanel
            RoomListPage {
                id: roomList
                anchors.fill: parent
                account: view.account
                mainView: view
            }
            QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 12
            QQC2.SplitView.maximumWidth: Kirigami.Units.gridUnit * 40
            QQC2.SplitView.preferredWidth: layout.roomListWidth
        }

        Item {
            id: roomArea
            QQC2.SplitView.fillWidth: true
            QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 16

            GridLayout {
                anchors.fill: parent
                columns: view.gridSize
                rowSpacing: Style.gap
                columnSpacing: Style.gap

                Repeater {
                    id: panes
                    model: 16

                    // One room, or an empty pane waiting for one.
                    delegate: Panel {
                        id: pane

                        required property int index
                        readonly property string roomId: view.paneRooms[index] || ""
                        readonly property RoomPage page: loader.item as RoomPage
                        readonly property bool active: index === view.activePane
                        // Outlined when there are several.
                        selected: active && view.paneCount > 1

                        // In the grid (a smaller window shows fewer panes). Not "visible": that is
                        // also false while something covers the whole view (a picture opened),
                        // and the rooms must stay as they are under it.
                        readonly property bool inGrid: index < view.paneCount
                        visible: inGrid
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        // Equal shares, whatever the content would like.
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 1

                        function load() {
                            if (pane.inGrid && pane.roomId.length > 0) {
                                loader.setSource(Qt.resolvedUrl("RoomPage.qml"), { account: view.account, roomId: pane.roomId })
                            } else {
                                loader.source = ""
                            }
                        }
                        onRoomIdChanged: load()
                        onInGridChanged: {
                            // Its panel's pages may hold on to the room page going away.
                            if (!inGrid) {
                                view.stackAt(pane.index)?.clear(QQC2.StackView.Immediate)
                            }
                            load()
                        }
                        Component.onCompleted: load()

                        Loader {
                            id: loader
                            anchors.fill: parent
                            onItemChanged: {
                                if (pane.active) {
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
                                value: pane.active || view.paneCount === 1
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
                    }
                }
            }
        }

        // Room details, a person, a thread: one at a time, pages pushed on top of each other.
        Panel {
            id: sidePanel
            visible: view.sidePanelOpen
            QQC2.SplitView.minimumWidth: Kirigami.Units.gridUnit * 14
            QQC2.SplitView.maximumWidth: Kirigami.Units.gridUnit * 45
            QQC2.SplitView.preferredWidth: layout.sidePanelWidth
            ColumnLayout {
                anchors.fill: parent
                // Clear of the round corners.
                anchors.bottomMargin: Style.rowInset
                spacing: 0

                // Rooms side by side: which one this panel is about (if one), marked as its pane is.
                QQC2.Control {
                    id: owner
                    readonly property var pane: panes.itemAt(view.activePane)
                    readonly property RoomPage page: owner.pane ? owner.pane.page : null
                    Layout.fillWidth: true
                    Layout.margins: Style.rowInset
                    Layout.bottomMargin: 0
                    visible: view.paneCount > 1 && owner.page !== null && !owner.everywhere
                    readonly property bool everywhere: view.sideStack !== null && view.sideStack.currentItem instanceof MessageSearchPage
                                                       && view.sideStack.currentItem.everywhere
                    leftPadding: Kirigami.Units.largeSpacing
                    rightPadding: Kirigami.Units.largeSpacing
                    topPadding: Kirigami.Units.smallSpacing
                    bottomPadding: Kirigami.Units.smallSpacing
                    background: Rectangle {
                        radius: Style.rowRadius
                        color: Qt.alpha(Kirigami.Theme.highlightColor, 0.2)
                    }
                    contentItem: RowLayout {
                        spacing: Kirigami.Units.smallSpacing
                        RoundAvatar {
                            Layout.preferredWidth: Kirigami.Units.iconSizes.small
                            Layout.preferredHeight: Kirigami.Units.iconSizes.small
                            name: owner.page ? owner.page.title : ""
                            source: owner.page ? owner.page.avatar : ""
                        }
                        QQC2.Label {
                            Layout.fillWidth: true
                            text: owner.page ? owner.page.title : ""
                            elide: Text.ElideRight
                            textFormat: Text.PlainText
                            font.bold: true
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Repeater {
                        id: stacks
                        model: 16
                        delegate: QQC2.StackView {
                            required property int index
                            anchors.fill: parent
                            clip: true
                            visible: index === view.activePane
                            // The panel is the pages' background.
                            onCurrentItemChanged: {
                                if (!currentItem) {
                                    return
                                }
                                currentItem.background = null
                                const scrollView = currentItem.contentItem as QQC2.ScrollView
                                if (scrollView) {
                                    Style.slimScrollBar(scrollView)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Component.onCompleted: {
        view.sideStack = stacks.itemAt(view.activePane) as QQC2.StackView
        view.restorePanes()
    }
}
