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

    readonly property ImapConfigQuick settings: root.configuration.controller as ImapConfigQuick

    KI18nContext {
        id: _tr
        translationDomain: "akonadi_imap_resource"
    }

    title: _tr.i18nc("@title:window", "IMAP Account Configuration")

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.gridUnit
        autoSeparators: true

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
            currentIndex: encryptionDelegate.indexOfValue(root.settings.encryption)
            onActivated: index => root.settings.encryption = encryptionDelegate.valueAt(index)
        }

        FormCard.FormTextFieldDelegate {
            label: _tr.i18nc("@label:textbox", "Port:")
            text: root.settings.port
            inputMethodHints: Qt.ImhDigitsOnly
            validator: IntValidator {
                bottom: 1
                top: 65535
            }
            onTextEdited: root.settings.port = text
        }

        FormCard.FormTextFieldDelegate {
            label: _tr.i18nc("@label:textbox", "Username:")
            text: root.settings.username
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            onTextEdited: root.settings.username = text
        }

        FormCard.FormCheckDelegate {
            text: _tr.i18nc("@option:check", "Use OAuth2")
            description: _tr.i18n("For supported providers such as Gmail and Outlook.")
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
