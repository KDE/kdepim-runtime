// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.kirigamiaddons.formcard as FormCard

FormCard.FormCard {
    id: root

    required property string reloadText
    required property list<googleCollection> items
    required property list<string> selection

    signal reloadRequested()
    signal selectionEdited(string id, bool checked)

    autoSeparators: true

    Repeater {
        model: root.items

        FormCard.FormCheckDelegate {
            required property googleCollection modelData

            text: modelData.title
            checked: root.selection.includes(modelData.id)
            onToggled: root.selectionEdited(modelData.id, checked)
        }
    }

    FormCard.FormButtonDelegate {
        text: root.reloadText
        icon.name: "view-refresh"
        onClicked: root.reloadRequested()
    }
}
