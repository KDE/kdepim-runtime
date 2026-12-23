// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#include "birthdaysconfigquick.h"
#include "settings.h"

BirthdaysConfigQuick::BirthdaysConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent)
    : AgentConfigurationQuickBase(config, identifier, parent)
{
    Settings::instance(config);
}

void BirthdaysConfigQuick::load()
{
    AgentConfigurationQuickBase::load();
    Settings::self()->load();
    mEnableAlarm = Settings::enableAlarm();
    mAlarmDays = Settings::alarmDays();
    Q_EMIT settingsChanged();
}

bool BirthdaysConfigQuick::save()
{
    Settings::setEnableAlarm(mEnableAlarm);
    Settings::setAlarmDays(mAlarmDays);
    return Settings::self()->save() && AgentConfigurationQuickBase::save();
}

AKONADI_AGENTCONFIG_QUICK_FACTORY(BirthdaysConfigQuickFactory,
                                  "birthdaysconfigquick.json",
                                  BirthdaysConfigQuick,
                                  "org.kde.akonadi.birthdaysconfig",
                                  "ConfigurationPage")

#include "birthdaysconfigquick.moc"
#include "moc_birthdaysconfigquick.cpp"
