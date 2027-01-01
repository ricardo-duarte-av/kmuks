# SPDX-License-Identifier: GPL-3.0-or-later
include(ECMAddTests)

ecm_add_tests(
    ServerUrlTest.cpp
    FrameTest.cpp
    AccountStoreTest.cpp
    ConnectionTest.cpp
    OutboxTest.cpp
    TimelineTest.cpp
    ButtonsTest.cpp
    MediaPrepTest.cpp
    PreferencesTest.cpp
    CommandsTest.cpp
    PowerLevelsTest.cpp
    SpaceOrderTest.cpp
    SvgHtmlTest.cpp
    SearchQueryTest.cpp
    PillsTest.cpp
    BridgeDeliveryTest.cpp
    LINK_LIBRARIES kmukscore Qt6::Gui Qt6::Test
)

# An app class with no dependency on the rest: built into its test directly.
ecm_add_test(MovingListModelTest.cpp ${CMAKE_SOURCE_DIR}/src/app/MovingListModel.cpp
    TEST_NAME MovingListModelTest
    LINK_LIBRARIES Qt6::Gui Qt6::Qml Qt6::Test
)
target_include_directories(MovingListModelTest PRIVATE ${CMAKE_SOURCE_DIR}/src/app)

ecm_add_test(ForegroundTest.cpp ${CMAKE_SOURCE_DIR}/src/app/Foreground.cpp
    TEST_NAME ForegroundTest
    LINK_LIBRARIES Qt6::Gui Qt6::DBus Qt6::Test
)
target_include_directories(ForegroundTest PRIVATE ${CMAKE_SOURCE_DIR}/src/app)

ecm_add_test(MessageSenderTest.cpp ${CMAKE_SOURCE_DIR}/src/app/MessageSender.cpp
    TEST_NAME MessageSenderTest
    LINK_LIBRARIES kmukscore KF6::I18n Qt6::Test
)
target_include_directories(MessageSenderTest PRIVATE ${CMAKE_SOURCE_DIR}/src/app)
