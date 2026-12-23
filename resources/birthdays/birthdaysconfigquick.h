// SPDX-FileCopyrightText: 2026 Carl Schwan <carl@carlschwan.eu>
// SPDX-License-Identifier: LGPL-2.0-or-later

#pragma once

#include <Akonadi/AgentConfigurationQuickBase>
#include <qqmlregistration.h>

class BirthdaysConfigQuick : public Akonadi::AgentConfigurationQuickBase
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Created by the agent configuration factory")
    Q_PROPERTY(bool enableAlarm MEMBER mEnableAlarm NOTIFY settingsChanged)
    Q_PROPERTY(int alarmDays MEMBER mAlarmDays NOTIFY settingsChanged)

public:
    BirthdaysConfigQuick(const KSharedConfigPtr &config, const QString &identifier, QObject *parent);

    void load() override;
    [[nodiscard]] bool save() override;

Q_SIGNALS:
    void settingsChanged();

private:
    bool mEnableAlarm = true;
    int mAlarmDays = 1;
};
