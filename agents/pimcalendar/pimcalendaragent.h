/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "interfaces/pimcalendar_types.h"

#include <Akonadi/AgentBase>
#include <QMap>

namespace Akonadi
{
class PimCalendarAgent : public AgentBase
{
    Q_OBJECT
public:
    explicit PimCalendarAgent(const QString &id);
    ~PimCalendarAgent() override;

    [[nodiscard]] QList<QVariantMap> getServers() const;
    [[nodiscard]] PimCalendarItemList getCalendars() const;

Q_SIGNALS:
    /**
     * Emitted when a new server is created
     */
    void serverCreated(PimCalendarItem server);

    /**
     * Emitted when a server is deleted
     */
    void serverDeleted(const QString &serverId);
};
}
