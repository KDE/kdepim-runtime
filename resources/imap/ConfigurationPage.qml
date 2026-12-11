// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.ki18n
import org.kde.kirigamiaddons.components as Components
import org.kde.kirigamiaddons.formcard as FormCard
import org.kde.akonadi as Akonadi

Akonadi.AgentConfigurationPage {
    id: root

    readonly property ImapConfigQuick settings: root.configuration.controller as ImapConfigQuick

    KI18nContext {
        id: _tr
        translationDomain: "akonadi_imap_resource"
    }

    title: _tr.i18nc("@title:window", "IMAP Account Configuration")
    saving: root.settings.saving
    saveHandler: () => {
        if (root.settings.requiresCacheReset) {
            confirmationLoader.active = true;
        } else {
            root.configuration.save();
        }
    }

    header: Kirigami.InlineMessage {
        position: Kirigami.InlineMessage.Position.Header
        visible: text.length > 0
        text: root.settings.saveError
        type: Kirigami.MessageType.Error
    }

    Connections {
        target: root.configuration.controller
        function onPasswordStored(): void {
            root.configuration.save();
        }
    }

    data: Loader {
        id: confirmationLoader
        active: false

        sourceComponent: Components.MessageDialog {
            id: confirmationDialog
            parent: root.Controls.Overlay.overlay
            dialogType: Components.MessageDialog.Warning
            title: _tr.i18nc("@title:dialog", "Confirm IMAP Account Changes")
            subtitle: _tr.i18nc("@info", "Changing the server address or username will clear the local mail cache and download all mail for this account again. Do you want to continue?")
            standardButtons: Controls.Dialog.Save | Controls.Dialog.Cancel
            onAccepted: root.configuration.save()
            onClosed: confirmationLoader.active = false
            Component.onCompleted: confirmationDialog.open()
        }
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.gridUnit
        autoSeparators: true
        enabled: !root.saving

        FormCard.FormTextFieldDelegate {
            label: _tr.i18nc("@label:textbox", "IMAP server:")
            text: root.settings.server
            inputMethodHints: Qt.ImhUrlCharactersOnly
            onTextEdited: root.settings.server = text
        }

        FormCard.FormComboBoxDelegate {
            id: encryptionDelegate

            text: _tr.i18nc("@label:listbox", "Encryption:")
            textRole: "label"
            valueRole: "value"
            model: [
                { label: _tr.i18nc("@item:inlistbox", "SSL/TLS"), value: ImapConfigQuick.Tls },
                { label: _tr.i18nc("@item:inlistbox", "STARTTLS"), value: ImapConfigQuick.StartTls },
                { label: _tr.i18nc("@item:inlistbox", "None"), value: ImapConfigQuick.None },
            ]
            currentIndex: encryptionDelegate.model.findIndex(option => option.value === Number(root.settings.encryption))
            onActivated: index => root.settings.encryption = encryptionDelegate.model[index].value
        }

        FormCard.FormSpinBoxDelegate {
            label: _tr.i18nc("@label:textbox", "Port:")
            from: 1
            to: 65535
            value: root.settings.port
            onValueModified: root.settings.port = value
        }

        FormCard.FormTextFieldDelegate {
            label: _tr.i18nc("@label:textbox", "Username:")
            text: root.settings.username
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            onTextEdited: root.settings.username = text
        }

        FormCard.FormCheckDelegate {
            visible: root.settings.canChooseOAuth2
            text: _tr.i18nc("@option:check", "Use OAuth2")
            description: _tr.i18nc("@info", "Turn this off to use a Google app password.")
            checked: root.settings.oauth2
            onToggled: root.settings.oauth2 = checked
        }

        FormCard.FormPasswordFieldDelegate {
            label: _tr.i18nc("@label:textbox", "Password:")
            placeholderText: root.settings.needsPassword ? "" : _tr.i18n("Leave blank to keep the saved password.")
            visible: root.settings.usesPassword
            text: root.settings.password
            onTextEdited: root.settings.password = text
        }
    }
}
