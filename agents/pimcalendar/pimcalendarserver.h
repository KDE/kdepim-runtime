/*
    SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "interfaces/pimcalendar_types.h"

#include <QObject>
#include <QVariantMap>

namespace Akonadi
{
class PimCalendarServer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString id READ id)

public:
    explicit PimCalendarServer(const QString &serverId, QObject *parent = nullptr);
    ~PimCalendarServer() override;

    [[nodiscard]] QString id() const;
    [[nodiscard]] QList<QVariantMap> getCalendars() const;

Q_SIGNALS:
    void calendarCreated(const PimCalendarItem &calendar);
    void calendarChanged(const PimCalendarItem &calendar);
    void calendarDeleted(const QString &serverId, const QString &calendarId);

private:
    QString mServerId;
};
} // namespace Akonadi
