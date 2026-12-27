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
    readonly property bool knownProvider: root.settings.accountType !== ImapConfigQuick.Other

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
        function onCredentialsStored(): void {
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

        FormCard.FormComboBoxDelegate {
            id: accountTypeDelegate

            enabled: !root.settings.signingIn
            text: _tr.i18nc("@label:listbox", "Account type:")
            textRole: "label"
            valueRole: "value"
            model: [
                { label: _tr.i18nc("@item:inlistbox", "Gmail or Google Workspace"), value: ImapConfigQuick.Gmail },
                { label: _tr.i18nc("@item:inlistbox", "Outlook.com or Microsoft 365"), value: ImapConfigQuick.Microsoft },
                { label: _tr.i18nc("@item:inlistbox", "Other IMAP server"), value: ImapConfigQuick.Other },
            ]
            currentIndex: accountTypeDelegate.model.findIndex(option => option.value === Number(root.settings.accountType))
            onActivated: index => root.settings.accountType = accountTypeDelegate.model[index].value
        }

        FormCard.FormTextFieldDelegate {
            // Google tells us the address after signing in
            visible: root.settings.accountType !== ImapConfigQuick.Gmail || !root.settings.oauth2
            enabled: !root.settings.signingIn
            label: root.knownProvider ? _tr.i18nc("@label:textbox", "Email address:") : _tr.i18nc("@label:textbox", "Username:")
            text: root.settings.username
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            onTextEdited: root.settings.username = text
            onEditingFinished: root.settings.detectAccountType()
        }

        FormCard.FormTextFieldDelegate {
            visible: !root.knownProvider
            enabled: !root.settings.signingIn
            label: _tr.i18nc("@label:textbox", "IMAP server:")
            text: root.settings.server
            inputMethodHints: Qt.ImhUrlCharactersOnly
            onTextEdited: root.settings.server = text
        }

        FormCard.FormComboBoxDelegate {
            id: encryptionDelegate

            visible: !root.knownProvider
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
            visible: !root.knownProvider
            label: _tr.i18nc("@label:textbox", "Port:")
            from: 1
            to: 65535
            value: root.settings.port
            onValueModified: root.settings.port = value
        }

        FormCard.FormCheckDelegate {
            visible: root.settings.canChooseOAuth2
            enabled: !root.settings.signingIn
            text: _tr.i18nc("@option:check", "Sign in with Google")
            description: _tr.i18nc("@info", "Turn this off to use an app password instead.")
            checked: root.settings.oauth2
            onToggled: root.settings.oauth2 = checked
        }

        FormCard.FormButtonDelegate {
            visible: root.settings.oauth2
            enabled: root.settings.signingIn || root.settings.canChooseOAuth2 || root.settings.username.trim().length > 0
            text: root.settings.signingIn ? _tr.i18nc("@action:button", "Cancel Sign-in") : _tr.i18nc("@action:button", "Configure Account…")
            description: root.settings.signingIn ? _tr.i18nc("@info:status", "Continue in your web browser") : root.settings.signedInAccount || _tr.i18nc("@info:status", "Not configured")
            icon.name: root.settings.signingIn ? "dialog-cancel" : "configure"
            onClicked: root.settings.signingIn ? root.settings.cancelSignIn() : root.settings.signIn()
        }

        FormCard.FormTextDelegate {
            visible: root.settings.accountType === ImapConfigQuick.Microsoft
            description: _tr.i18nc("@info", "IMAP access must be turned on in your Outlook settings.")
        }

        FormCard.FormPasswordFieldDelegate {
            label: _tr.i18nc("@label:textbox", "Password:")
            placeholderText: root.settings.needsPassword ? "" : _tr.i18n("Leave blank to keep the saved password.")
            visible: root.settings.usesPassword
            text: root.settings.password
            onTextEdited: root.settings.password = text
        }
    }

    FormCard.FormHeader {
        visible: !root.knownProvider
        title: _tr.i18nc("@title:group", "Server Filters")
    }

    FormCard.FormCard {
        id: sieveCard

        readonly property bool customServer: root.settings.sieveSupport && !root.settings.sieveReuseConfig
        readonly property bool customLogin: sieveCard.customServer && root.settings.sieveLogin === ImapConfigQuick.CustomLogin

        visible: !root.knownProvider
        autoSeparators: true
        enabled: !root.saving && !root.settings.signingIn

        FormCard.FormCheckDelegate {
            text: _tr.i18nc("@option:check", "Server supports Sieve filters")
            checked: root.settings.sieveSupport
            onToggled: root.settings.sieveSupport = checked
        }

        FormCard.FormSpinBoxDelegate {
            visible: root.settings.sieveSupport
            label: _tr.i18nc("@label:spinbox", "ManageSieve port:")
            from: 1
            to: 65535
            // Without digit grouping
            textFromValue: value => String(value)
            value: root.settings.sievePort
            onValueModified: root.settings.sievePort = value
        }

        FormCard.FormCheckDelegate {
            visible: root.settings.sieveSupport
            text: _tr.i18nc("@option:check", "Use the IMAP server and login")
            checked: root.settings.sieveReuseConfig
            onToggled: root.settings.sieveReuseConfig = checked
        }

        FormCard.FormTextFieldDelegate {
            visible: sieveCard.customServer
            label: _tr.i18nc("@label:textbox", "ManageSieve server:")
            text: root.settings.sieveServer
            inputMethodHints: Qt.ImhUrlCharactersOnly
            onTextEdited: root.settings.sieveServer = text
        }

        FormCard.FormComboBoxDelegate {
            id: sieveLoginDelegate

            visible: sieveCard.customServer
            text: _tr.i18nc("@label:listbox", "ManageSieve login:")
            textRole: "label"
            valueRole: "value"
            model: [
                { label: _tr.i18nc("@item:inlistbox", "Same as IMAP"), value: ImapConfigQuick.ImapLogin },
                { label: _tr.i18nc("@item:inlistbox", "Separate login"), value: ImapConfigQuick.CustomLogin },
                { label: _tr.i18nc("@item:inlistbox", "Anonymous"), value: ImapConfigQuick.AnonymousLogin },
            ]
            currentIndex: sieveLoginDelegate.model.findIndex(option => option.value === Number(root.settings.sieveLogin))
            onActivated: index => root.settings.sieveLogin = sieveLoginDelegate.model[index].value
        }

        FormCard.FormTextFieldDelegate {
            visible: sieveCard.customLogin
            label: _tr.i18nc("@label:textbox", "ManageSieve username:")
            text: root.settings.sieveUsername
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            onTextEdited: root.settings.sieveUsername = text
        }

        FormCard.FormPasswordFieldDelegate {
            visible: sieveCard.customLogin
            label: _tr.i18nc("@label:textbox", "ManageSieve password:")
            placeholderText: _tr.i18n("Leave blank to keep the saved password.")
            text: root.settings.sievePassword
            onTextEdited: root.settings.sievePassword = text
        }
    }
}
