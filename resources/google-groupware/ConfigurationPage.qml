// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: GPL-3.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import org.kde.akonadi as Akonadi
import org.kde.ki18n
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard

Akonadi.AgentConfigurationPage {
    id: root

    readonly property GoogleConfigQuick settings: root.configuration.controller as GoogleConfigQuick

    title: _tr.i18nc("@title:window", "Google Groupware Account Configuration")
    saving: root.settings.saving

    KI18nContext {
        id: _tr
        translationDomain: "akonadi_google_resource"
    }

    header: Kirigami.InlineMessage {
        position: Kirigami.InlineMessage.Position.Header
        visible: text.length > 0
        text: root.settings.errorMessage
        type: Kirigami.MessageType.Error
    }

    Connections {
        target: root.configuration.controller
        function onAccountStored(): void {
            root.configuration.save();
        }
    }

    FormCard.FormCard {
        Layout.topMargin: Kirigami.Units.gridUnit
        autoSeparators: true
        enabled: !root.saving

        FormCard.FormButtonDelegate {
            text: _tr.i18nc("@action:button", "Configure Account…")
            description: root.settings.accountName || _tr.i18nc("@info:status", "Not configured")
            icon.name: "configure"
            enabled: !root.settings.busy
            onClicked: root.settings.configureAccount()
        }

        FormCard.FormCheckDelegate {
            text: _tr.i18n("Enable interval refresh")
            checked: root.settings.enableRefresh
            onToggled: root.settings.enableRefresh = checked
        }

        FormCard.FormSpinBoxDelegate {
            id: interval
            label: _tr.i18nc("@label:spinbox", "Refresh interval (minutes):")
            from: 10
            to: 720
            enabled: root.settings.enableRefresh
            value: root.settings.refreshInterval
            onValueModified: root.settings.refreshInterval = interval.value
        }

        FormCard.FormDateTimeDelegate {
            id: eventsSince
            text: _tr.i18n("Fetch only events since:")
            dateTimeDisplay: FormCard.FormDateTimeDelegate.DateTimeDisplay.Date
            minimumDate: new Date(2000, 0, 1)
            maximumDate: new Date()
            value: root.settings.eventsSince
            onValueChanged: root.settings.eventsSince = eventsSince.value
        }
    }

    FormCard.FormHeader {
        title: _tr.i18nc("@title:group", "Enabled Calendars")
    }

    CollectionCard {
        reloadText: _tr.i18nc("@action:button", "Reload Calendars")
        items: root.settings.calendars
        selection: root.settings.selectedCalendars
        enabled: root.settings.hasAccount && !root.settings.busy && !root.saving
        onReloadRequested: root.settings.reload(GoogleConfigQuick.Calendars)
        onSelectionEdited: (id, checked) => root.settings.setSelected(GoogleConfigQuick.Calendars, id, checked)
    }

    FormCard.FormHeader {
        title: _tr.i18nc("@title:group", "Enabled Task Lists")
    }

    CollectionCard {
        reloadText: _tr.i18nc("@action:button", "Reload Task Lists")
        items: root.settings.taskLists
        selection: root.settings.selectedTaskLists
        enabled: root.settings.hasAccount && !root.settings.busy && !root.saving
        onReloadRequested: root.settings.reload(GoogleConfigQuick.TaskLists)
        onSelectionEdited: (id, checked) => root.settings.setSelected(GoogleConfigQuick.TaskLists, id, checked)
    }
}
