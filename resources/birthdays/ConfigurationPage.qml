// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

pragma ComponentBehavior: Bound

import QtQuick
import org.kde.akonadi as Akonadi
import org.kde.ki18n
import org.kde.kirigamiaddons.formcard as FormCard

Akonadi.AgentConfigurationPage {
    id: root

    readonly property BirthdaysConfigQuick settings: root.configuration.controller as BirthdaysConfigQuick

    title: _tr.i18nc("@title:window", "Birthdays & Anniversaries Configuration")

    KI18nContext {
        id: _tr
        translationDomain: "akonadi_birthdays_resource"
    }

    FormCard.FormHeader {
        title: _tr.i18nc("@title:group", "Reminder")
    }

    FormCard.FormCard {
        autoSeparators: true

        FormCard.FormCheckDelegate {
            text: _tr.i18nc("@option:check", "Set reminder")
            checked: root.settings.enableAlarm
            onToggled: root.settings.enableAlarm = checked
        }

        FormCard.FormSpinBoxDelegate {
            id: alarmDays
            label: _tr.i18nc("@label:spinbox", "Remind prior to event (days):")
            from: 0
            to: 355
            enabled: root.settings.enableAlarm
            value: root.settings.alarmDays
            onValueModified: root.settings.alarmDays = alarmDays.value
        }
    }
}
