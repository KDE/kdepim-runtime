/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "managerbase.h"
#include "pimdataprovider_types.h"

#include <Akonadi/AgentInstance>

namespace Akonadi
{
class CalendarServerManager : public ManagerBase
{
    Q_OBJECT

public:
    explicit CalendarServerManager(const QString &id, QObject *parent = nullptr);

    CalendarServerManager(const CalendarServerManager &) = delete;
    CalendarServerManager &operator=(const CalendarServerManager &) = delete;
    CalendarServerManager(CalendarServerManager &&) = delete;
    CalendarServerManager &operator=(CalendarServerManager &&) = delete;

    [[nodiscard]] PimDataProviderItemList getCalendars() const;

protected:
    bool supportsInstance(const AgentInstance &instance) override;
    void insertServer(const AgentInstance &instance) override;
    QString extractUrl(const AgentInstance &instance) override;
};
}
