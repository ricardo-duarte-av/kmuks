// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import pt.aguiarvieira.kmuks

/**
 * The account's push rules (m.push_rules), which decide on the server what notifies, on every
 * device: a switch pausing them all, keywords of one's own, and what each of the server's rules
 * does. Rooms' own settings are in each room.
 */
FormCard.FormCardPage {
    id: page

    required property Account account

    title: i18nc("@title", "Notifications")

    actions: [
        Kirigami.Action {
            icon.name: "window-close"
            text: i18nc("@action:button", "Close")
            shortcut: StandardKey.Cancel
            onTriggered: applicationWindow().pageStack.layers.pop()
        }
    ]

    property var rules: ({})
    function reload() {
        page.rules = page.account.accountData("m.push_rules").global || {}
    }
    Component.onCompleted: reload()
    Connections {
        target: page.account
        function onAccountDataChanged(types) {
            if (types.indexOf("m.push_rules") >= 0) {
                page.reload()
            }
        }
    }

    function rulesOf(kind) {
        return page.rules[kind] || []
    }
    function findRule(kind, id) {
        return rulesOf(kind).find(r => r.rule_id === id)
    }

    /** What a rule's actions come to: "off", "notify", "sound", "highlight-silent", "highlight", or "custom". */
    function presetOf(actions) {
        let notify = false, sound = false, highlight = false
        for (const action of actions || []) {
            if (action === "notify" || action === "coalesce") {
                notify = true
            } else if (action === "dont_notify") {
                // The same as no actions.
            } else if (action.set_tweak === "highlight") {
                highlight = action.value !== false
            } else if (action.set_tweak === "sound") {
                sound = true
            } else {
                return "custom"
            }
        }
        if (!notify) {
            return sound || highlight ? "custom" : "off"
        }
        if (highlight) {
            return sound ? "highlight" : "highlight-silent"
        }
        return sound ? "sound" : "notify"
    }
    function actionsOf(preset) {
        if (preset === "off") {
            return []
        }
        const actions = ["notify"]
        if (preset === "highlight" || preset === "highlight-silent") {
            actions.push({ set_tweak: "highlight", value: true })
        }
        if (preset === "sound" || preset === "highlight") {
            actions.push({ set_tweak: "sound", value: "default" })
        }
        return actions
    }

    function update(params, what) {
        page.account.exec("update_push_rule", params, true, error => {
            if (error) {
                applicationWindow().showPassiveNotification(i18nc("@info", "Could not change %1: %2", what, error))
            }
        })
    }
    function setEnabled(kind, rule, enabled, what) {
        update({ kind: kind, rule_id: rule.rule_id, action: enabled ? "enable" : "disable" }, what)
    }
    function setPreset(kind, rule, preset, what) {
        update({ kind: kind, rule_id: rule.rule_id, action: "put_actions", actions: actionsOf(preset) }, what)
    }

    readonly property var ruleNames: ({
        ".m.rule.is_user_mention": i18nc("@label push rule", "Mentions of you"),
        ".m.rule.contains_display_name": i18nc("@label push rule", "Messages with your display name"),
        ".m.rule.contains_user_name": i18nc("@label push rule", "Messages with your user name"),
        ".m.rule.is_room_mention": i18nc("@label push rule", "@room mentions"),
        ".m.rule.roomnotif": i18nc("@label push rule", "@room mentions (older clients)"),
        ".m.rule.invite_for_me": i18nc("@label push rule", "Invitations"),
        ".m.rule.call": i18nc("@label push rule", "Calls"),
        ".m.rule.encrypted_room_one_to_one": i18nc("@label push rule", "Encrypted direct messages"),
        ".m.rule.room_one_to_one": i18nc("@label push rule", "Direct messages"),
        ".m.rule.encrypted": i18nc("@label push rule", "Encrypted group messages"),
        ".m.rule.message": i18nc("@label push rule", "Group messages"),
        ".m.rule.tombstone": i18nc("@label push rule", "Room upgrades"),
        ".m.rule.suppress_notices": i18nc("@label push rule", "Messages from bots"),
        ".m.rule.member_event": i18nc("@label push rule", "People joining and leaving"),
        ".m.rule.reaction": i18nc("@label push rule", "Reactions"),
        ".m.rule.suppress_edits": i18nc("@label push rule", "Edits"),
        ".m.rule.room.server_acl": i18nc("@label push rule", "Server access changes"),
        ".m.rule.poll_start_one_to_one": i18nc("@label push rule", "Polls in direct messages"),
        ".m.rule.poll_start": i18nc("@label push rule", "Polls in groups"),
        ".m.rule.poll_end_one_to_one": i18nc("@label push rule", "Poll results in direct messages"),
        ".m.rule.poll_end": i18nc("@label push rule", "Poll results in groups"),
    })
    /** The server's rules, in the order they are checked (the master switch apart). */
    readonly property var serverRules: {
        const out = []
        for (const kind of ["override", "content", "underride"]) {
            for (const rule of rulesOf(kind)) {
                if (rule.rule_id.startsWith(".") && rule.rule_id !== ".m.rule.master") {
                    out.push({ kind: kind, rule: rule })
                }
            }
        }
        return out
    }
    readonly property var keywords: rulesOf("content").filter(r => !r.rule_id.startsWith("."))
    /** Rules of one's own other than keywords and rooms' settings. */
    readonly property var otherRules: {
        const out = []
        for (const kind of ["override", "sender", "underride"]) {
            for (const rule of rulesOf(kind)) {
                const roomRule = (rule.conditions || []).some(c => c.key === "room_id")
                if (!rule.rule_id.startsWith(".") && !roomRule) {
                    out.push({ kind: kind, rule: rule })
                }
            }
        }
        return out
    }
    readonly property int roomRuleCount: rulesOf("room").length
        + rulesOf("override").filter(r => !r.rule_id.startsWith(".") && (r.conditions || []).some(c => c.key === "room_id")).length

    readonly property var presetChoices: [
        { text: i18nc("@item:inlistbox notification", "Off"), value: "off" },
        { text: i18nc("@item:inlistbox notification", "Notify"), value: "notify" },
        { text: i18nc("@item:inlistbox notification", "Notify with sound"), value: "sound" },
        { text: i18nc("@item:inlistbox notification", "Highlight"), value: "highlight-silent" },
        { text: i18nc("@item:inlistbox notification", "Highlight with sound"), value: "highlight" },
    ]

    /** A rule's switch and what it does. */
    component RuleRow: FormCard.AbstractFormDelegate {
        id: ruleRow
        required property string kind
        required property var rule
        property string label: rule.rule_id
        property string detail: ""
        property bool removable: false
        readonly property string preset: page.presetOf(rule.actions)
        background: null
        contentItem: RowLayout {
            spacing: Kirigami.Units.largeSpacing
            QQC2.Switch {
                checked: ruleRow.rule.enabled !== false
                onToggled: page.setEnabled(ruleRow.kind, ruleRow.rule, checked, ruleRow.label)
                Accessible.name: i18nc("@action:button", "Use %1", ruleRow.label)
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                opacity: ruleRow.rule.enabled !== false ? 1 : 0.6
                QQC2.Label {
                    Layout.fillWidth: true
                    text: ruleRow.label
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: ruleRow.detail
                    textFormat: Text.PlainText
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                    elide: Text.ElideRight
                }
            }
            QQC2.ComboBox {
                enabled: ruleRow.rule.enabled !== false
                model: ruleRow.preset === "custom"
                       ? page.presetChoices.concat([{ text: i18nc("@item:inlistbox notification", "Custom"), value: "custom" }])
                       : page.presetChoices
                textRole: "text"
                valueRole: "value"
                currentIndex: model.findIndex(c => c.value === ruleRow.preset)
                onActivated: index => {
                    if (model[index].value !== "custom") {
                        page.setPreset(ruleRow.kind, ruleRow.rule, model[index].value, ruleRow.label)
                    }
                }
                Accessible.name: i18nc("@label:listbox", "What %1 does", ruleRow.label)
            }
            QQC2.ToolButton {
                visible: ruleRow.removable
                icon.name: "edit-delete"
                text: i18nc("@action:button", "Remove")
                display: QQC2.AbstractButton.IconOnly
                onClicked: page.update({ kind: ruleRow.kind, rule_id: ruleRow.rule.rule_id, action: "delete" }, ruleRow.label)
                QQC2.ToolTip.text: text
                QQC2.ToolTip.visible: hovered
            }
        }
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.largeSpacing
        FormCard.FormTextDelegate {
            text: i18nc("@info", "These rules live on your Matrix server and apply to all your devices and clients. Each room can override them in its settings.")
            textItem.wrapMode: Text.Wrap
        }
        FormCard.FormDelegateSeparator {}
        FormCard.FormSwitchDelegate {
            readonly property var master: page.findRule("override", ".m.rule.master")
            visible: master !== undefined
            text: i18nc("@option:check", "Pause all notifications")
            description: i18nc("@info", "Nothing notifies until this is turned off again.")
            checked: master !== undefined && master.enabled === true
            onToggled: page.setEnabled("override", master, checked, text)
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Keywords")
    }
    FormCard.FormCard {
        FormCard.FormTextDelegate {
            visible: page.keywords.length === 0
            text: i18nc("@info", "Words that notify you wherever they are written. You have none yet.")
            textItem.wrapMode: Text.Wrap
        }
        Repeater {
            model: page.keywords
            delegate: RuleRow {
                required property var modelData
                kind: "content"
                rule: modelData
                label: modelData.pattern || modelData.rule_id
                removable: true
            }
        }
        FormCard.AbstractFormDelegate {
            background: null
            contentItem: RowLayout {
                QQC2.TextField {
                    id: newKeyword
                    Layout.fillWidth: true
                    placeholderText: i18nc("@info:placeholder", "A word to be notified about")
                    onAccepted: addKeyword.clicked()
                }
                QQC2.Button {
                    id: addKeyword
                    icon.name: "list-add"
                    text: i18nc("@action:button", "Add")
                    enabled: newKeyword.text.trim().length > 0
                    onClicked: {
                        const word = newKeyword.text.trim()
                        page.update({
                            kind: "content",
                            rule_id: word,
                            action: "put",
                            new_content: { pattern: word, actions: page.actionsOf("highlight") }
                        }, word)
                        newKeyword.text = ""
                    }
                }
            }
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "What notifies")
    }
    FormCard.FormCard {
        Repeater {
            model: page.serverRules
            delegate: RuleRow {
                required property var modelData
                kind: modelData.kind
                rule: modelData.rule
                label: page.ruleNames[modelData.rule.rule_id] || modelData.rule.rule_id
                detail: page.ruleNames[modelData.rule.rule_id] ? "" : modelData.kind
            }
        }
    }

    FormCard.FormHeader {
        title: i18nc("@title:group", "Other rules")
        visible: page.otherRules.length > 0
    }
    FormCard.FormCard {
        visible: page.otherRules.length > 0
        Repeater {
            model: page.otherRules
            delegate: RuleRow {
                required property var modelData
                kind: modelData.kind
                rule: modelData.rule
                detail: modelData.kind
                removable: true
            }
        }
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.largeSpacing
        visible: page.roomRuleCount > 0
        FormCard.FormTextDelegate {
            text: i18ncp("@info", "%1 room has a setting of its own, changed in its settings.",
                         "%1 rooms have a setting of their own, changed in their settings.", page.roomRuleCount)
            textItem.wrapMode: Text.Wrap
        }
    }

    Item {
        Layout.preferredHeight: Kirigami.Units.gridUnit
    }
}
