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
    LINK_LIBRARIES kmukscore Qt6::Gui Qt6::Test
)
