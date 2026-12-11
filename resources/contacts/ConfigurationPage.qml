// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts

import org.kde.kirigami as Kirigami
import org.kde.ki18n
import org.kde.kirigamiaddons.formcard as FormCard
import org.kde.akonadi as Akonadi

Akonadi.AgentConfigurationPage {
    id: root

    readonly property ContactsConfigQuick settings: root.configuration.controller as ContactsConfigQuick

    KI18nContext {
        id: _tr
        translationDomain: "akonadi_contacts_resource"
    }

    title: _tr.i18nc("@title:window", "Personal Contacts Configuration")

    header: Kirigami.InlineMessage {
        position: Kirigami.InlineMessage.Position.Header
        visible: text.length > 0
        text: root.settings.errorMessage
        type: Kirigami.MessageType.Error
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.gridUnit
        autoSeparators: true

        FormCard.FormFolderDelegate {
            id: folderDelegate

            label: _tr.i18nc("@label:textbox", "Directory:")
            enabled: root.settings.pathEditable
            currentFolder: root.settings.folderUrl
            onAccepted: root.settings.selectFolder(folderDelegate.selectedFolder)
        }

        FormCard.FormCheckDelegate {
            text: _tr.i18nc("@option:check", "Read only")
            description: _tr.i18nc("@info", "Read-only mode is enabled automatically for folders you cannot write to.")
            checked: root.settings.readOnly
            enabled: root.settings.readOnlyEditable
            onToggled: root.settings.readOnly = checked
        }
    }
}
