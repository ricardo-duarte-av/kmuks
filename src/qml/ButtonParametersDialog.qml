// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

/**
 * Asks for the parameters of a button's MSC4391 command before it runs: a switch for booleans, a
 * choice for a set of literals, a number field for integers, text for the rest.
 */
Kirigami.Dialog {
    id: dialog

    /** The button, as the timeline's "buttons" role gives it. */
    required property var button

    title: button.label.length > 0 ? button.label : button.name
    preferredWidth: Kirigami.Units.gridUnit * 22
    standardButtons: Kirigami.Dialog.Ok | Kirigami.Dialog.Cancel
    onClosed: destroy()

    /** How a parameter is asked for: "bool", "int", "choice" (with literals), "list" or "text". */
    function kindOf(schema) {
        if (!schema) {
            return "text"
        }
        if (schema.schema_type === "primitive") {
            return schema.type === "boolean" ? "bool" : schema.type === "integer" ? "int" : "text"
        }
        if (schema.schema_type === "union" && (schema.variants || []).every(v => v.schema_type === "literal")) {
            return "choice"
        }
        if (schema.schema_type === "literal") {
            return "choice"
        }
        if (schema.schema_type === "array") {
            return "list"
        }
        return "text"
    }

    function literals(schema) {
        if (schema.schema_type === "literal") {
            return [schema.value]
        }
        return (schema.variants || []).map(v => v.value)
    }

    /** The values entered, by parameter key; optional ones left empty are left out. */
    function values() {
        const result = {}
        for (let i = 0; i < fields.count; ++i) {
            const field = fields.itemAt(i)
            const value = field.value()
            if (value !== undefined) {
                result[field.parameter.key] = value
            }
        }
        return result
    }

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

        Repeater {
            id: fields
            model: dialog.button.parameters

            delegate: ColumnLayout {
                id: field
                required property var modelData
                readonly property var parameter: modelData
                readonly property string kind: dialog.kindOf(modelData.schema)
                readonly property var defaultValue: modelData["fi.mau.default_value"]

                function value() {
                    switch (kind) {
                    case "bool":
                        return toggle.checked
                    case "choice":
                        return choice.currentIndex >= 0 ? dialog.literals(parameter.schema)[choice.currentIndex] : undefined
                    case "int": {
                        const text = textField.text.trim()
                        return text.length === 0 && parameter.optional ? undefined : parseInt(text, 10)
                    }
                    case "list": {
                        const items = textField.text.split(",").map(s => s.trim()).filter(s => s.length > 0)
                        return items.length === 0 && parameter.optional ? undefined : items
                    }
                    default: {
                        const text = textField.text
                        return text.length === 0 && parameter.optional ? undefined : text
                    }
                    }
                }

                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing

                QQC2.Label {
                    Layout.fillWidth: true
                    text: field.parameter.optional ? i18nc("@label optional command parameter", "%1 (optional)", field.parameter.key)
                                                   : field.parameter.key
                    font.bold: true
                }
                QQC2.Label {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: {
                        const description = field.parameter.description
                        if (typeof description === "string") {
                            return description
                        }
                        // Extensible text: the plain variant.
                        const plain = description && description["m.text"] ? description["m.text"].find(t => !t.mimetype || t.mimetype === "text/plain") : null
                        return plain ? plain.body : ""
                    }
                    wrapMode: Text.Wrap
                    font: Kirigami.Theme.smallFont
                    opacity: 0.7
                }
                QQC2.Switch {
                    id: toggle
                    visible: field.kind === "bool"
                    checked: field.defaultValue === true
                    Accessible.name: field.parameter.key
                }
                QQC2.ComboBox {
                    id: choice
                    Layout.fillWidth: true
                    visible: field.kind === "choice"
                    model: field.kind === "choice" ? dialog.literals(field.parameter.schema).map(v => String(v)) : []
                    currentIndex: field.kind === "choice" && field.defaultValue !== undefined
                                  ? Math.max(0, dialog.literals(field.parameter.schema).indexOf(field.defaultValue)) : 0
                    Accessible.name: field.parameter.key
                }
                QQC2.TextField {
                    id: textField
                    Layout.fillWidth: true
                    visible: field.kind === "text" || field.kind === "int" || field.kind === "list"
                    text: field.defaultValue !== undefined && field.kind !== "bool" && field.kind !== "choice" ? String(field.defaultValue) : ""
                    placeholderText: field.kind === "list" ? i18nc("@info:placeholder", "Comma-separated values") : ""
                    inputMethodHints: field.kind === "int" ? Qt.ImhDigitsOnly : Qt.ImhNone
                    validator: field.kind === "int" ? intValidator : null
                    Accessible.name: field.parameter.key
                    onAccepted: dialog.accept()
                }
                IntValidator {
                    id: intValidator
                }
            }
        }
    }
}
