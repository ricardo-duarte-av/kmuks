// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami

Kirigami.Page {
    id: page

    signal aboutRequested()

    title: i18nc("@title", "Welcome")

    actions: [
        Kirigami.Action {
            text: i18nc("@action:button", "About kmuks")
            icon.name: "help-about"
            displayHint: Kirigami.DisplayHint.AlwaysHide
            onTriggered: page.aboutRequested()
        }
    ]

    Kirigami.PlaceholderMessage {
        anchors.centerIn: parent
        width: parent.width - Kirigami.Units.gridUnit * 4

        icon.source: "qrc:/icons/pt.aguiarvieira.kmuks.svg"
        text: i18nc("@info", "Welcome to kmuks")
        explanation: i18nc("@info", "Connecting to a gomuks backend is coming soon.")
    }
}
