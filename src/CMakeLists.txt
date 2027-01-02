# SPDX-License-Identifier: GPL-3.0-or-later

# Everything that talks to gomuks and holds its data, without UI: unit-tested on its own.
add_library(kmukscore STATIC
    core/AccountStore.cpp
    core/ExecClient.cpp
    core/Frame.cpp
    core/GomuksConnection.cpp
    core/GomuksHttp.cpp
    core/Protocol.cpp
    core/ServerUrl.cpp
    core/Outbox.cpp
    core/Session.cpp
    core/TimelineContent.cpp
    core/Buttons.cpp
    core/Blurhash.cpp
    core/Thumbnail.cpp
    core/VideoFrameGrabber.cpp
    core/Preferences.cpp
    core/MatrixUri.cpp
    core/Pills.cpp
    core/BotCommands.cpp
    core/Emoji.cpp
    core/AudioWaveform.cpp
    core/PowerLevels.cpp
    core/SpaceOrder.cpp
    core/SearchQuery.cpp
    core/SvgHtml.cpp
    core/BridgeDelivery.cpp
    core/BridgeScanner.cpp
)
# The emoji list (tools/generate-emoji.py).
qt_add_resources(kmukscore kmukscore_data PREFIX /kmuks FILES data/emoji.json)
target_include_directories(kmukscore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(kmukscore PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::Multimedia)

add_executable(kmuks
    main.cpp
)

set_source_files_properties(qml/Style.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(kmuks
    URI pt.aguiarvieira.kmuks
    VERSION 1.0
    SOURCES
        app/Account.cpp app/Account.h
        app/RoomSettings.cpp app/RoomSettings.h
        app/AccountManager.cpp app/AccountManager.h
        app/MediaImageProvider.cpp app/MediaImageProvider.h
        app/RoomListModel.cpp app/RoomListModel.h
        app/TimelineModel.cpp app/TimelineModel.h
        app/TextBoxes.cpp app/TextBoxes.h
        app/EventListModel.cpp app/EventListModel.h
        app/MovingListModel.cpp app/MovingListModel.h
        app/MediaTransfers.cpp app/MediaTransfers.h
        app/MemberListModel.cpp app/MemberListModel.h
        app/AppSettings.cpp app/AppSettings.h
        app/CompletionModel.cpp app/CompletionModel.h
        app/EmojiPickerModel.cpp app/EmojiPickerModel.h
        app/VoiceRecorder.cpp app/VoiceRecorder.h
        app/BlurhashImageProvider.cpp app/BlurhashImageProvider.h
        app/MapTileProvider.cpp app/MapTileProvider.h
        app/Foreground.cpp app/Foreground.h
        app/MessageSender.cpp app/MessageSender.h
        app/Notifier.cpp app/Notifier.h
        app/TrayIcon.cpp app/TrayIcon.h
    QML_FILES
        qml/Main.qml
        qml/TextBackground.qml
        qml/LinkedText.qml
        qml/AboutPage.qml
        qml/ConnectionBanner.qml
        qml/LoginPage.qml
        qml/RoomListPage.qml
        qml/RoomPage.qml
        qml/DeliveryTicks.qml
        qml/MessageDelegate.qml
        qml/ImageViewer.qml
        qml/RoomInfoPage.qml
        qml/UserPage.qml
        qml/MainView.qml
        qml/PaneHeader.qml
        qml/Style.qml
        qml/Panel.qml
        qml/RowBackground.qml
        qml/SlimScrollBar.qml
        qml/ComposerBox.qml
        qml/SendButton.qml
        qml/ScrollDownButton.qml
        qml/SpacesBar.qml
        qml/SettingsPage.qml
        qml/CompletionPopup.qml
        qml/EmojiPicker.qml
        qml/EmojiPickerView.qml
        qml/SendFilesDialog.qml
        qml/ShareDialog.qml
        qml/NotificationRulesPage.qml
        qml/IgnoredUsersPage.qml
        qml/RoomPermissionsPage.qml
        qml/RoomStatePage.qml
        qml/VideoPlayer.qml
        qml/AudioPlayer.qml
        qml/PollView.qml
        qml/EditHistoryDialog.qml
        qml/CreatePollDialog.qml
        qml/LinkPreview.qml
        qml/RoomSettingsPage.qml
        qml/SpaceRoomsPage.qml
        qml/RoomDirectoryPage.qml
        qml/OrderSpacesDialog.qml
        qml/InviteDialog.qml
        qml/LeaveRoomDialog.qml
        qml/MapPreview.qml
        qml/AppSettingsPage.qml
        qml/EventSourceWindow.qml
        qml/PinnedMessagesPage.qml
        qml/RoundAvatar.qml
        qml/MessageListView.qml
        qml/EventContextView.qml
        qml/MessageSearchPage.qml
        qml/PreferenceList.qml
        qml/RoomPreferencesPage.qml
        qml/ThreadPage.qml
        qml/ButtonParametersDialog.qml
)

qt_add_resources(kmuks "kmuks-icons"
    PREFIX "/"
    BASE ${CMAKE_SOURCE_DIR}/data
    FILES ${CMAKE_SOURCE_DIR}/data/icons/${KMUKS_APP_ID}.svg
)

target_include_directories(kmuks PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/app)
target_compile_definitions(kmuks PRIVATE KMUKS_APP_ID="${KMUKS_APP_ID}")

target_link_libraries(kmuks PRIVATE
    kmukscore
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Widgets
    Qt6::Network
    Qt6::Svg
    Qt6::Concurrent
    Qt6::Multimedia
    Qt6::DBus
    KF6::I18n
    KF6::I18nQml
    KF6::CoreAddons
    KF6::DBusAddons
    KF6::Notifications
    KF6::StatusNotifierItem
    KF6::WindowSystem
    KF6::IconThemes
    KF6::ConfigWidgets
    Qt6Keychain::Qt6Keychain
)

install(TARGETS kmuks ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
