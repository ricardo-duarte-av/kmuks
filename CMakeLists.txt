# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.25)

project(kmuks VERSION 0.1.0 LANGUAGES CXX)

set(KMUKS_APP_ID "pt.aguiarvieira.kmuks")

set(QT_MIN_VERSION "6.8.0")
set(KF_MIN_VERSION "6.10.0")

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMSetupVersion)
include(ECMFindQmlModule)
include(FeatureSummary)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

ecm_setup_version(${PROJECT_VERSION}
    VARIABLE_PREFIX KMUKS
    VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/src/kmuks-version.h"
)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS
    Core Gui Qml Quick QuickControls2 Widgets Network Svg DBus Concurrent Multimedia
)
find_package(Qt6Keychain REQUIRED)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS
    Kirigami I18n CoreAddons DBusAddons Notifications WindowSystem IconThemes ConfigWidgets StatusNotifierItem
)

ecm_find_qmlmodule(org.kde.kirigamiaddons.formcard 1.0)
ecm_find_qmlmodule(org.kde.kirigamiaddons.components 1.0)

include(CTest)

qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)

add_subdirectory(src)
add_subdirectory(data)
if(BUILD_TESTING)
    find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)
    add_subdirectory(autotests)
endif()

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
