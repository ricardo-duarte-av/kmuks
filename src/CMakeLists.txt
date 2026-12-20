# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(kmuks
    main.cpp
)

qt_add_qml_module(kmuks
    URI pt.aguiarvieira.kmuks
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/WelcomePage.qml
        qml/AboutPage.qml
)

qt_add_resources(kmuks "kmuks-icons"
    PREFIX "/"
    BASE ${CMAKE_SOURCE_DIR}/data
    FILES ${CMAKE_SOURCE_DIR}/data/icons/${KMUKS_APP_ID}.svg
)

target_include_directories(kmuks PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(kmuks PRIVATE KMUKS_APP_ID="${KMUKS_APP_ID}")

target_link_libraries(kmuks PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Widgets
    Qt6::Network
    Qt6::Svg
    KF6::I18n
    KF6::I18nQml
    KF6::CoreAddons
    KF6::DBusAddons
    KF6::Notifications
    KF6::WindowSystem
    KF6::IconThemes
    KF6::ConfigWidgets
)

install(TARGETS kmuks ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
