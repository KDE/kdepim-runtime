// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import org.kde.akonadi as Akonadi
import org.kde.ki18n
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

Akonadi.AgentConfigurationPage {
    id: root

    readonly property DirectoryResourceConfigQuickBase settings: root.configuration.controller as DirectoryResourceConfigQuickBase

    title: _tr.i18nc("@title:window", "Directory Resource Configuration")

    KI18nContext {
        id: _tr
        translationDomain: "akonadi_directory_resource"
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.gridUnit
        autoSeparators: true

        FormCard.FormTextFieldDelegate {
            id: pathField
            label: _tr.i18nc("@label:textbox", "Directory:")
            description: _tr.i18nc("@info", "If the directory does not exist, it will be created.")
            text: root.settings.path
            enabled: root.settings.pathEditable
            status: Kirigami.MessageType.Error
            statusMessage: pathField.text.length === 0 || root.settings.pathValid
                ? ""
                : _tr.i18nc("@info:status", "Enter the absolute path of a directory.")
            onTextEdited: root.settings.path = pathField.text
            trailing: Controls.ToolButton {
                icon.name: "document-open-folder"
                text: _tr.i18nc("@action:button", "Select Directory")
                display: Controls.AbstractButton.IconOnly
                onClicked: folderDialogLoader.active = true
                Controls.ToolTip.text: text
                Controls.ToolTip.visible: hovered
            }
        }

        FormCard.FormCheckDelegate {
            text: _tr.i18nc("@option:check", "Read only")
            description: _tr.i18nc("@info", "No changes will be written. Enabled automatically for directories you cannot write to.")
            enabled: root.settings.readOnlyEditable
            checked: root.settings.readOnly
            onToggled: root.settings.readOnly = checked
        }
    }

    Loader {
        id: folderDialogLoader
        active: false
        sourceComponent: FolderDialog {
            onAccepted: {
                root.settings.setFolderUrl(selectedFolder);
                folderDialogLoader.active = false;
            }
            onRejected: folderDialogLoader.active = false
            Component.onCompleted: open()
        }
    }
}
