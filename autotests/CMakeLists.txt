# SPDX-License-Identifier: GPL-3.0-or-later
include(ECMAddTests)

ecm_add_tests(
    ServerUrlTest.cpp
    FrameTest.cpp
    AccountStoreTest.cpp
    ConnectionTest.cpp
    LINK_LIBRARIES kmukscore Qt6::Test
)
