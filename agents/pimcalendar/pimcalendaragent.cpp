/*
SPDX-FileCopyrightText: 2026 Noham Devillers <noham.devillers@enioka.com>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "pimcalendaragent.h"
#include "managementadaptor.h"
#include "pimcalendarserver.h"

#include <QDBusConnection>

namespace Akonadi
{
PimCalendarAgent::PimCalendarAgent(const QString &id)
    : AgentBase(id)
{
    registerPimCalendarDBusTypes();

    new ManagementAdaptor(this);

    QDBusConnection::sessionBus().registerObject(QStringLiteral("/org/kde/pim/calendar1/Management"), this, QDBusConnection::ExportAdaptors);

    const QString service = QStringLiteral("org.kde.pim.calendar1.") + id;
    QDBusConnection::sessionBus().registerService(service);
}

PimCalendarAgent::~PimCalendarAgent() = default;

QList<QVariantMap> PimCalendarAgent::getServers() const
{
    return {};
}

PimCalendarItemList PimCalendarAgent::getCalendars() const
{
    return {};
}

} // namespace Akonadi

AKONADI_AGENT_CORE_MAIN(Akonadi::PimCalendarAgent)

#include "moc_pimcalendaragent.cpp"
